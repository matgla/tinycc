# param_copy_alias renames a struct operand onto a local source below -32768: the 16-bit offset wraps

**Status:** open · **Severity:** correctness (miscompile, plain C) · **Found:** 2026-12-04 (function review of `pca_try`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary
A STRUCT-typed IR operand keeps its stack offset in the 16-bit `u.s.aux_data` (`svalue_to_iroperand` calls `tcc_error` if
the offset does not fit; `frame.c` keeps such objects in place in a big frame for the same reason). `pca_try` renames each operand
that names the destination `t` onto the source `s` (`noff = c->src + (off - c->dst)`) and, for a STRUCT operand, stores
`r.u.s.aux_data = (int16_t)noff` (line 504) without a range test. For a parameter source `pca_try` has `c->src + c->size > 32767`
(line 405); the local-source branch (lines 396-404) has no such bound. A source declared after a big array lies below -32768,
while `t`, declared before the array, is near 0, so the destination's STRUCT operands are valid and the source's offset is not:
the rename wraps and the operand names another place in the frame (or above it).

## Reproducer
`i1.c`:
```c
#include <stdio.h>
struct S { int a, b, c, d; };
__attribute__((noinline)) int use(struct S v, int k) { return v.a * 3 + v.b * 5 + v.c * 7 + v.d * 11 + k; }
__attribute__((noinline)) int touch(char *p, int n) { p[0] = 1; p[n - 1] = 2; return p[0] + p[n - 1]; }
__attribute__((noinline)) int fn(int x, int y)
{
  struct S t;
  char big[40000];
  struct S s = {x, y, x + 1, y + 1};
  t = s;
  int r = touch(big, 40000);
  return r + use(t, x);
}
int main(void)
{
  printf("%d\n", fn(3, 4));
  return 0;
}
```
```
hosts (clang ASan/UBSan, clang -O2, gcc -O2), tcc -O0:  118
tcc -O1, -O2, -Os:                                      6
```
IR of `fn` after `param_copy_alias`: the 8 copy instructions are NOPs, the stores initialising `s` still say
`StackLoc[-40044]` .. `StackLoc[-40032]`, and the by-value argument that named `t` (`PARAM0[call_1] StackLoc[-20]` before) now says
`PARAM0[call_1] StackLoc[25492]`, which is `(int16_t)-40044`. The callee gets 16 bytes from some other place.

## Root cause
source/opt/flat/memory/param_copy_alias.c: `pca_try`, rename loop, line 504 `r.u.s.aux_data = (int16_t)noff;`, reached for a local
source because the local branch (lines 396-404) never bounds `c->src` the way line 405 does for a parameter.

Missing condition: the new offset of a STRUCT operand fits in `int16_t`.

## Regression lock
none

## Likely fix
In the local-source branch also return 0 when `c->src < -32768` (conservative; it covers the call-buffer shape too, which goes
through the same rename). Better, return 0 before any edit when a STRUCT-typed operand in `c->dst`'s range would get a `noff`
outside `[-32768, 32767]`: the edit loop must not start and then give up.

**Fix complexity:** S
