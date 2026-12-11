# A file-scope tentative definition of an incomplete struct or unsized array gets no storage: undefined symbol at link

**Status:** open · **Severity:** rejects valid program (link error, every level) · **Found:** 2026-12-10 (Sonnet review of `decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`struct S; struct S s; struct S { int a, b; };` and `int arr[];` at file scope are tentative definitions (C11
6.9.2p2: at the end of the unit the object is defined, with the completed type, or as a one-element array; gcc warns
"array 'arr' assumed to have one element"). tcc sends both to `external_sym` as externs and nothing defines them later,
so the link fails.

## Reproducer
`out/b1.c` (struct) and `out/b2.c` (array); `out/a1.c` has both:
```c
#include <stdio.h>
struct S; struct S s; struct S { int a; int b; };
__attribute__((noinline)) int get(int i) { return s.a + s.b + i; }
int main(void) { printf("%d\n", get(1)); return 0; }
```
```c
#include <stdio.h>
int arr[];
__attribute__((noinline)) int get(int i) { return arr[0] + i; }
int main(void) { printf("%d\n", get(1)); return 0; }
```

| | output |
|---|---|
| gcc -O2, clang (ASan, UBSan), clang -O2 | `1` |
| tcc -O0, -O1 | `tcc: error: undefined symbol 's'` / `'arr'` |

Judge verdicts: a1.c, b1.c, b2.c `error`.

## Root cause
Pass: none (front end).
source/frontend/gen/decl/decl.c:3108-3117 (`decl`): an uninitialized file-scope array with no size (3112,
`type.ref->c < 0`) and an uninitialized non-static file-scope object of incomplete struct type (3116-3117) take the
`external_sym` branch as if declared `extern`. Nothing records that a definition is owed: if no later definition of
the name appears, it stays an undefined external.

Missing condition: a tentative definition of an incomplete type must still get storage at the end of the unit (the
completed struct, or one element for the array).

## Regression lock
none

## Likely fix
Remember such names as pending tentative definitions; at the end of the unit, for each one still undefined, give it
common/.bss storage of the completed struct's size, or of one element for an unsized array (error if the struct is
still incomplete).

**Fix complexity:** M
