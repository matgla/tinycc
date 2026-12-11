# reassoc merges two signed offsets into a wrapped constant that later folds trust

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Needs `-fno-vrp`. `(x + INT_MAX) + 2` becomes the signed `x + (INT_MIN+1)`, which overflows although the source does not.

## Reproducer
`out/reamin.c`:

```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fno-vrp")
#endif
#include <limits.h>
__attribute__((noinline)) int h(int *p)
{
  int x = *p;
  int y = (x + INT_MAX) + 2;
  return y > x;
}
int main(void)
{
  int v = -10;
  printf("%d\n", h(&v));
  return 0;
}
```

Hosts and tcc -O0 print `1`; tcc -O1, -O2 and -Os print `0`.

## Root cause
`source/opt/ssa/scalar/reassoc.c:reassoc_combine` (line 37, the ADD+ADD case at 43-44) adds the constants modulo 2^32 and keeps the ADD signed.
`ssa:cmp_offset_fold` (`co_find_delta`) then reads the sign of the constant as the order of `y` and `x`.
Disabling `ssa:cmp_offset_fold` hides it. The faulty rewrite is in reassoc.

Missing condition: a merged signed ADD/SUB constant does not overflow int32 (or the result is marked wrapping).

## Regression lock
None.

## Likely fix
In `reassoc_combine`, refuse (or mark the dest unsigned) when the signed sum of the constants leaves int32.
Check the flat `add_reassoc` for the same.

**Fix complexity:** S
