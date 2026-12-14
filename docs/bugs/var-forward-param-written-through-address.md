# ssa:var_forward forwards a PARAM over a store through the parameter's address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `ssa_opt_var_forward`) · **Reported by:** Claude Sonnet 5.5 (high, found; judge verdict `hit`)

## Summary

`ssa_opt_var_forward` rewrites `Ty <- Vn [LOAD|ASSIGN]` to `Ty <- stored_val [ASSIGN]` when `Vn` has one def `Vn <- stored_val`.
For `stored_val` it refuses an `is_lval` operand and a VAR, and nothing else. A PARAM that is not an lvalue passes. An inlined
helper binds its argument with `V1 <- P0 [STORE]` even when the caller's parameter has its address taken. If the helper then writes
the parameter through that address, the read of `V1` is rewritten into a read of `P0`, and `P0` holds the new value. The
"call between def and use" test (lines 1259-1269) does not help: it looks at the instruction indexes between the def and the use,
and the write here is a plain store through a pointer (the call version, where the call comes after the use in a loop, also
hits: `g1.c`).

Wrong code at -O1, -O2 and -Os in plain C when the function takes the fallback schedule (`tcc_ir_ssa_opt_run_fallback`: no
promotable VAR, i.e. the function has a computed goto, an `asm goto`, or a `__builtin_setjmp`). No known bug in README.md covers it
(`mx-narrow-forward-ignores-write-to-addrtaken-param.md` is the same shape in `ssa:loop_unroll_midexit`, another function).

Programs, all judged `hit`, in `/home/mateusz/.cache/tinycc-review/son55/cprop__ssa_opt_var_forward/out/`:
`j1.c` (computed goto, below), `j4.c` (`__builtin_setjmp`, no label at all), `j5.c` (`asm goto` under `#ifdef __TINYC__`),
`f1.c`, `g2.c` (the write is in an `if`, the read in another block), `g3.c` (the write goes through a pointer in a struct),
`g1.c` (the write is a call, placed after the read in a loop), `l1.c`.

## Reproducer

```c
#include <stdio.h>
static inline int h(int a, int *pp, int m)
{
  *pp = 100 + m;
  int b = a;
  return b;
}
__attribute__((noinline)) int f1(int p, int k, int m)
{
  int r = h(p, &p, m);
  void *tab[2] = {&&A, &&B};
  goto *tab[k & 1];
A:
  return r * 10 + p;
B:
  return r + p;
}
int main(void)
{
  printf("%d\n", f1(3, 0, 2));
  printf("%d\n", f1(3, 1, 2));
  return 0;
}
```

Hosts (clang ASan/UBSan, clang -O2, gcc -O2) and tcc -O0:

```
132
105
```

tcc -O1, -O2, -Os:

```
1122
204
```

The call `h(p, &p, m)` hands over the value 3; `r` is 3 and `p` is 102 afterwards. tcc returns `r == 102`.

With `TCC_DISABLE_PASS=ssa:var_forward` the object code of `f1` (checked with objdump, -O2) differs: without the pass the parameter is loaded
(`ldr r3, [sp, #4]`) before the store through `&p` and copied on; with the pass the load `ldr r2, [sp, #4]` comes after the store `str r5, [r4]`.

IR before `ssa:var_forward` (`-dump-ir-passes=all`, `ssa_rename`), the three rewrites it makes, marked:

```
0000: T0 <-- &P0
0001: V1 <-- P0 [STORE]                 def of V1: stored_val = P0, a PARAM that is not an lvalue
0002: V2 <-- T0 [STORE]
0003: V3 <-- P2 [STORE]
0004: T1 <-- V2 [ASSIGN]                -> T1 <-- T0 [ASSIGN]        (fine)
0005: T2 <-- V3 ADD #100
0006: T1***DEREF*** <-- T2 [STORE]      writes P0 through &P0
0007: V5 <-- V1 [LOAD]                  -> V5 <-- P0 [ASSIGN]        reads the new P0
0008: V0 <-- V5 [LOAD]                  -> V0 <-- P0 [ASSIGN]        (chain, same run)
```

## Second manifestation, not judged (clang rejects nested functions)

`out/b2.c`: `x` is captured by a nested function `inc` that adds 3; the loop copies `int y = x` and then calls `inc()`. The pass
forwards `V3 <- V0 [LOAD]` to `V3 <- #5` (the one visible def of `x`; the nested function's write is not an IR def of the parent, and the
pass, unlike `var_to_param_forward`, does not bail on `SET_CHAIN`; `variables_live_intervals[v].addrtaken`, which `nested.c` sets for a
captured variable, is not consulted either). The only call is after the use in the instruction order, so the linear call test finds none.
gcc -O2 and `x86_64-tcc -O0` print `76 26`; `x86_64-tcc -O1/-O2/-Os` print `40 20`;
`TCC_DISABLE_PASS=ssa:var_forward x86_64-tcc -O2` prints `76 26` again. The judge cannot give a verdict (clang: "function definition is not
allowed here"), so this is a lead, not a `hit`.

## Root cause

`source/opt/ssa/scalar/cprop.c: ssa_opt_var_forward`, lines 1275-1280: the checks on `stored_val` stop at `is_lval` and VAR. The
pass proves that the VAR `Vn` is not written between def and use (single def, not address-taken), but it never proves that the value it
puts in its place is unchanged. A PARAM that has its address taken, or that is stored to anywhere, changes under the use. The later tests
look only at calls in the index range `def_idx+1 .. i-1` (lines 1259-1269), so a store through a pointer is not seen, nor is a call that
runs between def and use by way of a loop back edge but sits after the use in the instruction order.

Missing condition: the PARAM named by `stored_val` is not address-taken (`tcc_ir_vreg_flag_addrtaken_get`) and is not the destination of any instruction, or no
instruction on any path from the def to the use may write it.

## Regression lock

None.

## Likely fix

In `ssa_opt_var_forward`, after line 1280: if `stored_vr` is a PARAM, refuse when the parameter is address-taken (the flag the nested-function and `&p`
code set) or has a def anywhere in the function (as `cprop_params_scan` / `cprop_param_written` already computes for `ssa:cprop`).
Alternatively forward only constants, symbol addresses and TEMPs. The call test (lines 1259-1269) should look at the blocks on any path from
def to use, not at the index range (`g1.c`).

**Fix complexity:** S
