# ssa:ptr_store_dse drops a store because it does not see a write to the root's own slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `tcc_ir_ssa_opt_ptr_store_dse`) · **Reported by:** zai-individual-coding-plan/GLM-5.4

## Summary

A store through a pointer is placed by the root it derives from. When the root is a **parameter** and something
writes that parameter's own slot between two stores through it, the second store is taken to cover the first and
the first is deleted. The pass knows only one way to write a slot: an instruction whose plain dest is the PARAM
vreg (`P0 <-- x [STORE]`). A write through the parameter's **address** (`*pp = other`, `T***DEREF*** <-- P1
[STORE]`, `pp = &p`) is an ordinary store through a temp for it.

Wrong code at -O1, -O2 and -Os.

## Reproducer

The parameter's address is taken, the write through it lies between the two stores:

```c
#include <stdio.h>
__attribute__((noinline)) void f(int *p, int *other) {
  int **pp = &p;
  *p = 1;
  *pp = other;
  *p = 2;
}
int main(void) {
  int a = 7, b = 8;
  f(&a, &b);
  printf("%d %d\n", a, b);
  return 0;
}
```

`1 2` at -O0, in clang -O0 with the sanitizers and in gcc -O0. `7 2` at -O1, -O2 and -Os: the first store went.

```
=== AFTER ssa:bitop_const_fold ===
0000: T4 <-- &P0
0001: T0 <-- P0 [ASSIGN]
0002: T0***DEREF*** <-- #1 [STORE]      root P0, offset 0
0003: T1 <-- T4 [ASSIGN]
0004: NOP
0005: T4***DEREF*** <-- P1 [STORE]      writes the slot of P0: for this pass a store through the temp T4
0006: T3 <-- P0 [ASSIGN]
0007: T3***DEREF*** <-- #2 [STORE]      root P0, offset 0: covers 0002
=== AFTER ssa:ptr_store_dse ===
0002: NOP
```

The same with `p[0]` for `*p`, and with `p[1]` for `*p` (the IR is the same, the stores are plain `STORE`s when the
pass runs): `1 2` at -O0, `7 2` and `10 20 30 2` at -O1, -O2, -Os, right at all three with
`TCC_DISABLE_PASS=ssa:ptr_store_dse`.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. Right with `TCC_DISABLE_PASS=ssa:ptr_store_dse`
at -O1, -O2 and -Os. `TCC_IR_EXEC=1 ./armv8m-tcc -ccompat -w -O2 -c t.c` reports `after ssa:ptr_store_dse:
memory differs at event 0`.

With the write of the slot behind an `if` (`*p = 1; if (c) *pp = other; *p = 2`) the program is right: the
jump target at the merge empties the list (185-186).

The write through the **static chain**, in a nested function: `p`'s address is not taken by any instruction, the
callee reaches the slot through the chain.

```c
#include <stdio.h>
__attribute__((noinline)) void f(int *p, int *other) {
  int *q = p + 1;
  __attribute__((noinline)) void g(void) { p = other; }
  g();
  *q = 1;
  p[1] = 2;
}
int main(void) {
  int a[2] = {10, 20}, b[2] = {30, 40};
  f(a, b);
  printf("%d %d %d %d\n", a[0], a[1], b[0], b[1]);
  return 0;
}
```

`10 1 30 2` at -O0 and in gcc -O0; `10 20 30 2` at -O1, -O2, -Os. The call is before both stores, so the list is
not at fault; `q` derives from the old `p`, `p` is the new one, and the two stores go to different objects:

```
=== AFTER ssa:cprop ===
0003: CALL GlobalSym(1592) CALL #0          g(): writes the slot of P0 of this frame
0004: T0 <-- T1 [ASSIGN]
0005: T1***DEREF*** <-- #1 [STORE]          root P0 (T1 = P0 + 4, taken before the call), offset 4
0006: P0 <-- #2 STORE_INDEXED #4            root P0, offset 4
=== AFTER ssa:ptr_store_dse ===
0005: NOP
```

This one needs two passes to go wrong: right with `TCC_DISABLE_PASS=ssa:ptr_store_dse,ssa:target_gens`, wrong
with either alone off (the second store is also rewritten by the ARM store generator, see
arm-store-add-imm-fusion-base-param-rewritten.md).

## Root cause

`source/opt/ssa/memory/ptr_store_dse.c`.

- `psd_resolve` (50-57): a PARAM is a stable root unless `param_redef[pos]` is set.
- The only writer of `param_redef` is the scan at 172-179: an instruction with a plain dest that is the PARAM vreg,
  with the `!is_lval` test of 173 for a STORE. `T4***DEREF*** <-- P1 [STORE]` has the temp `T4` as its dest.
- `T4 <-- &P0` (0000) records the address, and nobody asks about it: `is_target`/`param_redef` do not look at LEA.

The sibling `ssa_opt_copy_fwd` (copy_fwd.c:1871) and `tcc_ir_ssa_opt_guard_collapse` refuse a function with
`has_static_chain`/`captured_count`, but neither looks at this shape either. `load_cse.c:891-900` asks
`lcse_base_stable`, which also reads a `param_defs` table filled from plain dests only.

Missing condition: **nothing between the two stores writes the slot a PARAM root lives in, through its address or
through the static chain**.

## Regression lock

None.

## Likely fix

In the first scan, set `param_redef[pos] = 1` when an operand of any instruction is `&P` (`LEA` of the PARAM, a
STACKOFF/`Addr[P]` operand naming it) or when `ir->has_static_chain || ir->captured_count > 0 ||
tcc_state->nb_nested_funcs > 0` (the test `sra.c:813` uses). A conservative first step: a PARAM whose live interval
is `addrtaken` (`IRLiveInterval.addrtaken`, as `cmp_eq.c:130` does) is not a stable root.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The first scan of tcc_ir_ssa_opt_ptr_store_dse (opt/ssa/memory/ptr_store_dse.c:172-179) must set param_redef for &P operands and for functions with a static chain.)
