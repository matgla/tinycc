# yasc cast: adding const to an array's element type demands `unsafe_cast<qual>`

**Status:** open · **Severity:** rejects valid program (wrong error, yasc cast) · **Found:** 2026-12-10 (Sonnet review of `yc_qual_change`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`cast<as(const char (*view)[4])>(a)` with `char (*view a)[4]` is refused: "is a pointer conversion: unsafe_cast<qual(...)>".
The same cast one level up, `char *view` to `const char *view`, passes, and so does the plain initialisation
`const char (*view c)[4] = a;`. docs/yasc/casts.md (line 86) reserves `qual` for dropping a qualifier or adding const
below a non-const POINTER level (`char **` to `const char **`); an array is not a pointer level, so adding const to its
element is as safe as at level 0.

## Reproducer
out/qb2.c (`// diag:`, no expected diagnostic):
```c
// diag:
#pragma yasc
static char buf[2][4];
int f(void);
int f(void)
{
  char (*view a)[4] = buf;
  const char (*view c)[4] = cast<as(const char (*view)[4])>(a);
  return c[0][1];
}
```
| build | result |
|---|---|
| expected (docs/yasc/casts.md) | no diagnostic |
| tcc -O0 | `8: error: cast<as(const char (*view)[4])>: 'char (*view)[4]' to 'const char (*view)[4]' is a pointer conversion: unsafe_cast<qual(const char (*view)[4])>` |

Judge verdict `o0`. Also out/qa3.c (a run program, `// expect: 7` twice): its `char *` -> `const char *view` cast in g
(line 6) is accepted, the array-pointer cast in f (line 11) gets the error above (judge `error`); qa1.c is the same cast
with plain pointers.

## Root cause
Pass: none (front end, yasc cast check). source/frontend/gen/type/yasc_cast.c, yc_qual_change (178-200): yc_is_ptr
(line 195) is `VT_BTYPE == VT_PTR`, true for an array node too, so the walk treats the pointee array `char[4]` as pointer
level 0. That node carries no const, so all_const becomes 0 (193-194), and at level 1 the element gains const (191-192):
return 2, and yc_need (298) adds YC_QUAL and unsafe. (Deduced from the message: only `qual` is named, the source has no
qualifier to drop, so the return was 2, which needs a non-const level 0.)

Missing condition: an array node is not a pointer level; the walk must step through it to its element without
updating all_const (the array's qualifiers are its element's).

## Regression lock
none

## Likely fix
In yc_qual_change, when t1 and t2 are arrays, go to their elements before the level checks (do not count the array as
a level). The C-side check has the same shape: docs/bugs/cast-qual-array-level-false-warning.md (assign_check.c,
-Wcast-qual), a separate function.

**Fix complexity:** S
