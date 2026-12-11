# phi_copies replaces a phi of copies of a parameter with the parameter itself, though a nested function writes it through the static chain

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of the group `phi_dest_is_sole_def` .. `ssa_opt_phi_simplify` in `source/opt/ssa/cfg/phi.c`) · **Reported by:** claude-sonnet-5-5

## Summary

`phi_copies` (rule of `ssa:phi_simplify`) takes a phi whose operands are all `T <-- Pn [ASSIGN]` copies of one PARAM and rewrites every use of
the phi dest to `Pn`. It first asks `phi_param_is_stable` whether the PARAM holds its entry value everywhere. That function looks for a `LEA`
of the PARAM and for an instruction whose dest is the PARAM, in the one function being compiled. A parameter that a **nested function**
captures is written by the callee through the static chain: the outer function has neither a `LEA` nor a dest write, only
`SET_CHAIN` / `CALL`. The test says "stable", the phi (the old value) is replaced by the parameter (the new value), and a use after the
call reads the value the nested function wrote. Wrong code at -O1, -O2 and -Os; -O0 is right.

## Reproducer

`out/phi_param_nested_write.c`. The `#ifdef` gives clang and gcc the plain statement `x += 5`, tcc gets the nested function that does the
same (clang has no nested functions).

```c
#include <stdio.h>

#ifdef __TINYC__
#define DECL_BUMP void bump(void) { x += 5; }
#define BUMP() bump()
#else
#define DECL_BUMP
#define BUMP() (x += 5)
#endif

__attribute__((noinline)) int t(int x, int c, int n)
{
  DECL_BUMP
  int s = 0;
  int y = (c & 1) ? x - (c - c) : x + (c - c);
  for (int i = 0; i < n; i++) {
    s += i + y;
    y = (c & i) ? x - (c - c) : x + (c - c);
  }
  BUMP();
  return s + y * 100 + x;
}

int main(void)
{
  printf("%d\n", t(3, 5, 4));
  return 0;
}
```

`y` is `x` (3) all the time; `x` is 8 after `bump`. Right: `18 + 300 + 8 = 326`.

| level | output |
|---|---|
| clang -fsanitize, clang -O2, gcc -O2 | `326` |
| tcc -O0 | `326` |
| tcc -O1, -O2, -Os | `826` |
| tcc -O2 with `TCC_DISABLE_PASS=gen:phi_copies` | `326` |

The judge says `hit`. IR of `t` before and after `ssa:phi_simplify` (the difference):

```
-0035: T10 <-- T16 MUL #100        T16 = phi of T2/T8/T27.. (copies of P0)
+0035: T10 <-- P0 MUL #100
 0032: FUNCPARAMVOID  FUNCPARAMVOID #0
 0033: SET_CHAIN /* R10 <- chain level */ #0
 0034: CALL GlobalSym(1589) CALL #0        <- bump(): P0 += 5 in the parent frame
```

The same pass also rewrote the uses inside the loop (`T5 <-- T17 ADD P0`), which are right only because nothing wrote `x` before them.

## Root cause

`source/opt/ssa/cfg/phi.c`: `phi_param_is_stable` (84-97) is the whole "stable PARAM" test of `phi_copies` (line 133); it reads only the instruction
list of this function: `LEA` with `src1 == pvr` (91) and `has_dest && dest == pvr` (93). A capture by a nested function is neither; the front end
only sets the `addrtaken` flag of the vreg (`prescan_captured_vars`). `gvn_src_addrtaken_param` (`scalar/gvn.c`) and `ce_params_scan`
(`cfg/cmp_eq.c`) read that flag (`tcc_ir_vreg_flag_addrtaken_get`, `li->addrtaken`); `phi_param_is_stable` does not, although its comment says it
follows "the rule VRP's param_stable uses" (which has the same gap, see `param-home-fwd-ignores-static-chain.md` for the same family in another pass).

Missing condition: **a PARAM whose address is taken or that a nested function captures (`addrtaken` flag) is not stable, because a call can write it.**

## Regression lock

None.

## Likely fix

In `phi_param_is_stable`, `if (tcc_ir_vreg_flag_addrtaken_get(ir, pvr)) return 0;` before the scan (the flag is set by the front end for every
capture, and for `&p` by the `LEA` put). An `asm volatile("add %0, %0, #5" : "+r"(x))` write and a `&x` passed to a callee were tried (`out/as1.c`, `out/lea1.c`): both are refused by the existing test (dest at 93, `LEA` at 91), no difference.

**Fix complexity:** S
