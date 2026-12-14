# ssa:ptr_iv_exit_subst substitutes at the exit label although a path that skips the loop also lands there

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `piv_try_candidate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The post-loop walk stops at a jump target only for `j > exit_target`. `exit_target` itself may be a join with a path that never ran the loop.

## Reproducer
-O1, -O2, -Os. Expected `1 10`, got `10 10` (-O0 and gcc/clang are right; the judge's IR run blames ssa:ptr_iv_exit_subst).

```c
#include <stdio.h>
__attribute__((noinline)) int f(int k) {
  int a[32]; int *p = a + 1; int i = 0;
  if (k) goto out;
  p = a;
  do { p++; i++; } while (i < 10);
out:
  return (int)(p - a);
}
int main(void) { printf("%d\n", f(1)); printf("%d\n", f(0)); return 0; }
```

## Root cause
`source/opt/ssa/loop/ptr_iv_exit_subst.c`, `ptr_iv_exit_subst_loop` line 395. `piv_try_candidate` checks the loop's entries only, not the exit block's predecessors.
Missing condition: the exit target is reached only from the loop's counted exit.

## Regression lock
none

## Likely fix
In `piv_try_candidate`, require the exit target's block to have the exit branch's block as its only predecessor (and not be a label or asm goto target), or retire all pointers when another branch targets `exit_target`.

**Fix complexity:** S
