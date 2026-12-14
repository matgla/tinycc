# `int a[] = {};` gets one element instead of zero

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An unsized array initialized with empty braces gets a size of one element. GNU C and C23 give it zero elements
(the comment in the code says so too). Static and local arrays alike.

## Reproducer
`out/d.c`:

```c
#include <stdio.h>
int e[] = {};
int main(void)
{
  int l[] = {};
  printf("%d %d\n", (int)sizeof e, (int)sizeof l);
  return 0;
}
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `0 0` |
| tcc -O0, -O1, -O2, -Os | `4 4` |

Judge verdict `o0`; -O1/-O2/-Os run with the judge's `tcc_run` (QEMU mps2-an505).

## Root cause
Pass: none (front end).
source/frontend/gen/init/alloc.c:248 calls `decl_design_flex(p, s, len)` with `len = 0` before the list loop.
`decl_design_flex` (source/frontend/gen/init/initializer.c:509) takes an element index and sets
`ref->c = index + 1` when `index >= ref->c`; for an unsized array (`c == -1`) that is 1. The comment at
alloc.c:245-247 says the size must be zero.

Missing condition: an empty list must leave the unsized array with count 0, not 1.

## Regression lock
none

## Likely fix
Call `decl_design_flex(p, s, len - 1)` at alloc.c:248 (index -1 sets `c = 0` when `c < 0`); check that the
flexible-array-member callers (`struct { int n; int a[]; } s = {1, {}}`) and the union bound check accept index -1.

**Fix complexity:** S
