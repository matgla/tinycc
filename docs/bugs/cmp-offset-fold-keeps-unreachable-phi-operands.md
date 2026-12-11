# cmp_offset_fold leaves phi operands from blocks it made unreachable

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Needs `-fno-vrp` (otherwise vrp folds the compare first). After a branch is folded to a JUMP, the stranded block still feeds the join's phi.

## Reproducer
`out/phimin.c`:

```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fno-vrp")
#endif
__attribute__((noinline)) int s(int x, int c, int d)
{
  int t = x + 1;
  int r = c;
  if (t < x)
    r = d;
  return r * 3;
}
int main(void)
{
  printf("%d\n", s(1, 2, 9));
  return 0;
}
```

Hosts and tcc -O0 print `6`; tcc -O1, -O2 and -Os print `3`.

## Root cause
Pass `ssa:cmp_offset_fold`, `ssa_opt_cmp_offset_fold`, lines 189-209 and 246. It only drops the direct edge from
the branch's block. The skipped block becomes unreachable but its phi operand at the join stays. `ssa:guard_collapse`
later removes the JUMP over the emptied block, and that block's phi copy then runs. `branch`, `switch_fold`, `vrp` and
`cprop` all call `ssa_opt_prune_unreachable_phis` after folding; this pass does not.
With `TCC_DISABLE_PASS=ssa:cmp_offset_fold` the difference goes away. `out/chain.c` is a variant printing garbage.

Missing condition: phi operands of every block the fold strands are removed, not only the folded edge's.

## Regression lock
None.

## Likely fix
Before returning: `if (changes > 0) changes += ssa_opt_prune_unreachable_phis(ctx);`

**Fix complexity:** S
