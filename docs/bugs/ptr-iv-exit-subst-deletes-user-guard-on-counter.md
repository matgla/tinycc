# ssa:ptr_iv_exit_subst deletes a pre-loop compare on the counter that is not the loop's zero-trip guard

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (review of `ssa_opt_ptr_iv_exit_subst` and its callees) · **Reported by:** GLM-5.4

## Summary

Once a pointer IV is substituted, `ptr_iv_exit_subst_loop` removes every `CMP` whose first source is the counter vreg
and whose `JUMPIF` targets past the loop, between the counter's init and the loop start, on the ground that a trip
count above zero proves the rotated zero-trip guard never fires. The compare's other operand, its condition and its
place in the control flow are not looked at: a user-written `if (i > k) goto after;` in front of the loop goes with
it. Wrong code at -O1, -O2 and -Os; -O0 is right. The same removal, with the same missing tests, is in
`lcs_fold_region` (`source/opt/flat/loop/const_sim.c` lines 1983-2002), see the second reproducer; the open report
`loop-elim-deletes-init-and-compare-before-loop.md` describes the pattern for `try_eliminate_loop` only.

## Reproducer

`out/p5.c`, judged `hit` (`irexec: ssa:ptr_iv_exit_subst`):

```c
#include <stdio.h>
__attribute__((noinline)) int run(int k) {
  int buf[20]; int i; int r = 0;
  int *V = buf;
  i = 5;
  if (i > 3) goto after;
  while (i < 10) { buf[i] = k; i++; V++; }
after:
  r += (int)(V - buf) * 10;
  r += i;
  return r;
}
int main(void) { printf("%d\n", run(7)); return 0; }
```

| clang -O0/-O1/-O2, gcc -O2, tcc -O0 | tcc -O1, -O2, -Os |
|---|---|
| `5` | **`60`** |

Before the pass: `0002: V0 <-- #5`, `0003: CMP V0,#3`, `0004: JMP to 18 if ">S"`, `0007: CMP V0,#10` ... After it the
user's compare is `0003: NOP`, `0004: NOP` (the dump shows this function after `ssa:ptr_iv_exit_subst`).

Second reproducer, `out/p3.c`, judged `hit` (`irexec: ssa:loop_unroll`), pointer IV on a global so that
`ptr_iv_exit_subst` declines and `ssa:loop_const_sim` does the removal; the guard survives `ssa:ptr_iv_exit_subst`
in the dump and is gone after `ssa:loop_const_sim`:

```c
struct S { int buf[8]; };
static struct S s;
__attribute__((noinline)) int run(void) {
  int i; int *V = s.buf;
  i = 5;
  if (i > 3) goto after;
  while (i < 10) { i++; V++; }
after:
  return (int)(V - s.buf);
}
```

Hosts and tcc -O0 print `0`; tcc -O2 and -Os print `5`.

## Root cause

`source/opt/ssa/loop/ptr_iv_exit_subst.c`: `ptr_iv_exit_subst_loop`, lines 349-366: the loop over `g` NOPs any
`CMP`/`JUMPIF` pair on `primary->vreg` whose target is `>= loop->end_idx` (line 363), without comparing the other
operand with `limit`, the token with the negated `cond`, or checking that the jump's fall-through is the loop and that
nothing between reads the counter. Same code in `lcs_fold_region`, `source/opt/flat/loop/const_sim.c:1983-2002`.

Missing condition: a deleted compare is the loop's own zero-trip guard, i.e. it tests the counter (unchanged since its
init) against the same limit with the negated exit condition and jumps to the loop's exit target.

## Regression lock

None.

## Likely fix

In both places, delete the pair only when the other operand is the constant `limit`, the token is the negation of the
exit condition (or the same condition with the jump on the other side), the target is the exit target, and no
instruction between the init and the loop other than that pair touches the counter. Otherwise keep it.

**Fix complexity:** M
