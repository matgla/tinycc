# ssa:loop_unroll unrolls a loop whose counter is written through a pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `find_induction_vars_ex`) · **Reported by:** claude-opus-5-5; the program is an earlier reviewer's, whose session ended before the report

## Summary

`find_induction_vars_ex` takes a VAR for an induction variable when one instruction of the loop names it as the
destination. A VAR whose address is taken can also be written by a store through a pointer. `ssa:loop_unroll` then
computes the trip count from init, step and limit, and clones the body that many times, the store included.

Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c) {
  int i, x = 0, s = 0;
  int *p = c ? &i : &x;
  for (i = 0; i < 4; i++) { *p = 10; s += 1; }
  return s * 1000 + i;
}
int main(void) { printf("%d %d\n", f(1), f(0)); return 0; }
```

| | output |
|---|---|
| clang -O0 with the sanitizers, tcc -O0, -O1 | `1011 4004` |
| tcc -O2, -Os | `4004 4004` |
| tcc -O2, `TCC_DISABLE_PASS=ssa:loop_unroll` | `1011 4004` |

`TCC_IR_EXEC=200 ./armv8m-tcc -ccompat -w -O2 -c t.c` reports `f: after ssa:loop_unroll: input 0: returns 0xfa4, was 0x3f3`.

```
=== AFTER ssa:loop_const_sim ===
0004: T0 <-- &V0
0010: V0 <-- #0 [ASSIGN]
0011: CMP V0,#4
0012: JMP to 21  if ">=S"
0013: T3 <-- V3 [ASSIGN]
0014: T3***DEREF*** <-- #10 [STORE]        V0, when T3 is &V0
0015: V2 <-- V2 ADD #1
0016: T2 <-- V0 [ASSIGN]
0017: V0 <-- T2 ADD #1
0018: JMP to 11
=== AFTER ssa:loop_unroll ===
                                           four copies of 0013-0016, then
0027: V0 <-- #4 [ASSIGN]
```

With `int *p = &i` alone the program is right: the address folds first and the store names V0.

## Root cause

`source/opt/flat/loop/iv_analysis.c`, `find_induction_vars_ex`: the count of definitions (86-96) looks at
`tcc_ir_op_dest_vreg` only, and nobody asks whether the address of V is taken. The caller
`source/opt/flat/loop/loop_unroll.c: try_unroll_loop_ivs` does not either; `collect_body_instructions`
(`loop_exit_analysis.c:237`) refuses calls and asm, and clones a plain STORE. The sibling
`source/opt/ssa/loop/loop_unroll.c:596` (`late_unroll_candidate`'s evaluator) does test `tcc_ir_vreg_flag_addrtaken_get`.

Missing condition: **nothing in the loop writes V except the increment, through a pointer or the static chain included**.

## Regression lock

None.

## Likely fix

In `find_induction_vars_ex`, next to the `volatile` test: no induction variable when the live interval of `dest_vr` is
`addrtaken`, or when a nested function can write it (`ir->has_static_chain || ir->captured_count > 0 ||
tcc_state->nb_nested_funcs > 0`). All six callers then have it. A loop without stores through pointers, calls and asm could
be kept; measure before adding that.

## Not verified

The other callers (strength reduction, const_sim, loop_eliminate, ptr_iv_exit_subst) with this shape: three programs, right.
The static chain: two programs with a call in the body, right; `collect_body_instructions` refuses the call.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: Same test as loop-elim-ignores-address-of-iv: addrtaken or static chain refusal in find_induction_vars_ex (opt/flat/loop/iv_analysis.c), inherited by all six callers.)

## Second way
loop-unroll-ignores-address-of-counter.md says the other callers of `find_induction_vars_ex`, ptr_iv_exit_subst among
them, were right on three programs. This do-while reaches it through ssa:ptr_iv_exit_subst: the counter `i` is written
by `bump(&i)` in the loop, so the loop runs 5 times, but the trip count is computed as 10 and the pointer read after the
loop is replaced by `a + 10` (out/i1.c):

```c
#include <stdio.h>
__attribute__((noinline)) void bump(int *x) { *x += 1; }
__attribute__((noinline)) int f(void) {
  int a[32]; int *p = a; int i = 0;
  do { bump(&i); p++; i++; } while (i < 10);
  return (int)(p - a);
}
int main(void) { printf("%d\n", f()); return 0; }
```

| gcc/clang | tcc -O0 | -O1 | -O2 | -Os | -O1/-O2 with TCC_DISABLE_PASS=ssa:ptr_iv_exit_subst |
|---|---|---|---|---|---|
| 5 | 5 | 10 | 10 | 10 | 5 |

Root cause as in loop-unroll-ignores-address-of-counter.md: `find_induction_vars_ex` (`source/opt/flat/loop/iv_analysis.c`,
called at `ptr_iv_exit_subst.c:265`) does not refuse an `addrtaken` vreg. The fix proposed there (refuse it in
`find_induction_vars_ex`) closes this way too; this program is a regression test for it.
