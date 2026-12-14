# ssa:vrp folds `CMP a, b LSL #1` as a repeat of the dominating `CMP a, b` (sv_try_fold_regreg ignores the barrel shift)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `ir_codegen_mark_orphaned_jumps`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, reduction, cause)

## Summary
`sv_try_fold_regreg` (source/opt/ssa/cfg/vrp.c:2724) folds a block's leading `CMP a,b ; JUMPIF c2` from the idom
pred's `CMP a,b ; JUMPIF c1` when the two CMPs have the same operands. A CMP's fused barrel shift
(`T0 <-- b SHL #1; CMP a,T0` becomes `CMP a,b` + an orig_index side-table shift) is not in the operands, and the
function never asks `tcc_ir_barrel_shift_at` for either CMP. So `if (a > b) { if (a > 2*b) ...` has its inner test
decided by the outer one: always true.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int q(int a, int b)
{
  int r;
  if (a > b) { if (a > 2 * b) r = 1; else return 5; }
  else r = 2;
  return r * 10;
}
int main(void) { printf("%d %d %d\n", q(2, 1), q(3, 1), q(1, 2)); return 0; }
```

| | output |
|---|---|
| gcc | `5 10 20` |
| tcc -O0 | `5 10 20` |
| tcc -O1, -O2, -Os | `10 10 20` |
| -O1 TCC_DISABLE_PASS=ssa:vrp | `10 10 20` (ra:redundant_cmp drops the CMP too: redundant-cmp-ignores-barrel-shift.md) |
| -O1 / -O2 / -Os TCC_DISABLE_PASS=ra:redundant_cmp | `10 10 20` (this bug) |
| -O1 TCC_DISABLE_PASS=ssa:vrp,ra:redundant_cmp | `5 10 20` |

Both passes drop the shifted compare, each one on its own. The pack's out/e2.c and out/d2.c (judge `hit`) are the
same shape with a loop after it; out/f1.c is fixed by disabling ra:redundant_cmp alone (vrp does not fire there).
IR (-dump-ir-passes): after the barrel fusion `CMP P0,T0` reads `CMP P0,P1`; ssa:vrp then turns the inner
`CMP P0,P1 ; JMP if "<=S"` into `NOP NOP`.

## Root cause
Pass: ssa:vrp. source/opt/ssa/cfg/vrp.c, `sv_try_fold_regreg` (2724-2791): the operand match at 2760
(`sv_same_operand` on src1/src2) is the whole identity test; the volatile bail at 2756 is there, a barrel-shift bail
is not (the other CMP folds of the file have one, e.g. 2674, 2826, 2906, 3049).
Missing condition: neither CMP carries a barrel shift (or both carry the same one).
Verified: a scratch build with `if (tcc_ir_barrel_shift_at(ir, cq) || tcc_ir_barrel_shift_at(ir, pcq)) return 0;`
after line 2757 emits `cmp.w r0, r1, lsl #1` again for out/e2.c's q1 under TCC_DISABLE_PASS=ra:redundant_cmp.

## Regression lock
none

## Likely fix
Add the barrel-shift bail above for both CMPs in `sv_try_fold_regreg` (fix redundant-cmp-ignores-barrel-shift.md
alongside it; the reproducer needs both to pass).

**Fix complexity:** S
