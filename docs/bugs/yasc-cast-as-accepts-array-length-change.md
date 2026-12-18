# yasc cast: `cast<as>` accepts a pointer-to-array whose length changes (`int (*)[3]` to `int (*)[4]`)

**Status:** open · **Severity:** missing diagnostic (yasc cast) · **Found:** 2026-12-10 (Sonnet review of `yc_same_unqualified`, reduced by claude-opus-5-5) · **Reported by:** Sonnet 5.5 (Claude Code) (program qa4.c), claude-opus-5-5 (verification, reduction)

## Summary
docs/yasc/casts.md (line 83): a change of the pointee type needs `ptr`. `int (*view)[3]` to `int (*view)[4]` changes
the pointee (`int[3]` to `int[4]`), yet `cast<as(int (*view)[4])>(a)` compiles without a word. A change of the element
type (`int[3]` to `long[3]`) is caught ("is a pointer conversion: cast<ptr(...)>").

## Reproducer
out/qb1.c (`// diag:`):
```c
// diag:
#pragma yasc
static int buf[2][4];
int f(void);
int f(void)
{
  int (*view a)[3] = cast<ptr(int (*view)[3])>(buf);
  int (*view c)[4] = cast<as(int (*view)[4])>(a); // expect-error: ptr
  return c[0][1];
}
```
| build | result |
|---|---|
| expected (docs/yasc/casts.md) | line 8: an error that names `ptr` |
| tcc -O0 | no diagnostic |

Judge verdict `o0`. (Sonnet's qa4.c casts a `view` PARAMETER, whose pointee is read-only, so there tcc asks for `qual`
for the dropped const and hides the length change; with a local, as above, nothing is reported.)

## Root cause
Pass: none (front end, yasc cast check). source/frontend/gen/type/yasc_cast.c, yc_same_unqualified (166-173): the walk
steps through every node with yc_is_ptr, which is true for an array node (VT_BTYPE == VT_PTR), and compares only the
final element types with compare_types; the array lengths (`type_size` / the array Sym's c) are never compared. yc_need
(lines 281 and 289) then sees "the same pointee" and asks for no `ptr`.

Missing condition: two array nodes are the same only when their lengths are (compare the array nodes themselves, e.g.
compare_types on the arrays with qualifiers ignored, instead of walking through them).

## Regression lock
none

## Likely fix
In yc_same_unqualified, stop the pointer walk at array nodes and compare them with compare_types(a, b, 1) (which checks
the length), or compare the element counts while stepping through.

**Fix complexity:** S
