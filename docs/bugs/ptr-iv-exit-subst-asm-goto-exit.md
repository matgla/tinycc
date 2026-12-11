# ssa:ptr_iv_exit_subst substitutes the full-trip pointer although an `asm goto` leaves the loop early

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `piv_try_candidate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The "counted exit is the only way out" scan looks at JUMP, JUMPIF, IJUMP and SWITCH_TABLE only. An `asm goto` label outside the loop is another way out.

## Reproducer
-O1, -O2, -Os. Expected `3 10`, got `10 10` (-O0 and gcc/clang are right; right with TCC_DISABLE_PASS=ssa:ptr_iv_exit_subst).

```c
#include <stdio.h>
__attribute__((noinline)) int f(int k) {
  int a[16]; int *p = a; int i = 0;
  do {
#ifdef __TINYC__
    asm goto("cmp %0, #0\n\tbne %l[out]" : : "r"(i == k) : "cc" : out);
#else
    asm goto("test %0, %0\n\tjne %l[out]" : : "r"(i == k) : "cc" : out);
#endif
    p++;
    i++;
  } while (i < 10);
out:
  return (int)(p - a);
}
int main(void) { printf("%d\n", f(3)); printf("%d\n", f(30)); return 0; }
```

## Root cause
`source/opt/ssa/loop/ptr_iv_exit_subst.c`, `ptr_iv_exit_subst_loop` lines 287-296 (called by `piv_try_candidate`, line 536).
Missing condition: no instruction in the loop, inline asm with goto labels included, leaves it other than the counted exit.

## Regression lock
none

## Likely fix
Reject a loop that holds an `asm goto` (or test its label targets like a JUMP's).

**Fix complexity:** S
