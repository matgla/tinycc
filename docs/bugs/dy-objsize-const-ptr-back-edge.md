# __builtin_dynamic_object_size gives a stale size after a goto back edge (const pointer, malloc(n))

**Status:** open · **Severity:** correctness (a wrong size, also the one the fortify checks use) · **Found:** 2026-12-05 (review of `builtin/objsize.c`, group `objsize_result`) · **Reported by:** GLM-5.4

## Summary
`p = malloc(n)` with a variable `n` is given the run-time value of `n` as its size. The compiler checks only
that `n` has no *store in the text* between the allocation and the use (`os_stores` count). A use reached again
through a back edge sees the value of a later store. For an ordinary pointer the label stops it
(`objsize_label` marks it), but a `const` pointer is exempt from that marking, so the hole stays open for it.

Judge verdict: `unclean` (hosts disagree: clang -O0+ASan `-1`, gcc -O2 and clang -O2 `21`, tcc `207` at every
-O); the masked form `dy-const-goto-mask.c` is `same`. tcc -O0 already differs from the -O2 hosts, so this can
not come out as a "hit"; the value is wrong at every level.

## Reproducer
`out/dy-const-goto.c`, any -O:

```c
#include <stdio.h>
#include <stdlib.h>
__attribute__((noinline)) unsigned long long f(int n) {
  void *const p = malloc(n);
  unsigned long long r = 0;
  int i = 0;
L:
  r += __builtin_dynamic_object_size(p, 0);
  n = 100;
  if (++i < 3) goto L;
  free(p);
  return r;
}
int main(void) { printf("%llu\n", f(7)); return 0; }
```

| level | output |
|---|---|
| clang -O0 -fsanitize=undefined,address | 18446744073709551613 (7 + unknown + unknown) |
| clang -O2 | 21 (7 + 7 + 7) |
| gcc -O2 | 21 |
| tcc -O0 / -O1 / -O2 / -Os | 207 (7 + 100 + 100) |

The object is 7 bytes on every pass; the second and third answers are wrong.

## Root cause
`source/frontend/gen/builtin/objsize.c`: `objsize_push_dynamic` line 768 accepts the dynamic size when
`f->os_stores == oi->h.nstores` (no store to `n` in the text since the allocation, `objsize_call_end` line 1681
taking the snapshot). The record is kept through the label only because `objsize_label` (line 347) skips
`const` pointers.

Missing condition: between the allocation and the use there is no back edge, i.e. no path on which a store to
`n` written after the use runs before it.

## Regression lock
none.

## Likely fix
Mark the followed allocation as "a label was passed since" when `objsize_label` runs (for a record whose heap
has `nsym`, const or not), and refuse in `objsize_push_dynamic` (return 0) when it is set; or have
`objsize_label` mark `const` pointers too when their heap record carries an `nsym`.

**Fix complexity:** M
