# `-Wformat` accepts `_BitInt` values and pointers for standard `%d`, `%s`, `%hhd` conversions

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `fmt_type_ok`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`_BitInt(8)` and `_BitInt(32)` values and pointers are accepted without a `-Wformat` warning by `printf("%d", ...)`, `printf("%s", ...)`, `scanf("%hhd", ...)`, and `scanf("%d", ...)`.

## Reproducer
`out/fmt_type_ok_bitint.c` (`// diag: -Wformat`):
```c
// diag: -Wformat
int myp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int mys(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));

void test(_BitInt(8) b8, _BitInt(8) *b8p, _BitInt(32) b32, _BitInt(32) *b32p)
{
    myp("%s", b8p);   // expect-warning: format
    myp("%d", b8);    // expect-warning: format
    myp("%d", b32);   // expect-warning: format
    mys("%hhd", b8p); // expect-warning: format
    mys("%d", b32p);  // expect-warning: format
}
```
| compiler | lines 7-11 |
|---|---|
| gcc -m32 -std=c23 -Wformat | warns on all five (`_BitInt(8) *`, `_BitInt(8)`, `_BitInt(32)`, `_BitInt(8) *`, `_BitInt(32) *`) |
| clang -m32 -std=c23 -Wformat | warns on all five |
| armv8m-tcc -O0/-O1/-O2/-Os -Wformat | no warning (judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wformat`). In `source/frontend/gen/expr/attr_checks.c`:
1. `fmt_type_ok` lines 1078-1079 promote `VT_BYTE`/`VT_SHORT` to `VT_INT` even when `IS_BITINT(t)` is set, stripping `VT_BITINT` from `_BitInt(8)`/`_BitInt(16)`.
2. `fmt_int_match` (lines 1053-1058) masks with `(t & (VT_BTYPE | VT_LONG)) == want`, ignoring `IS_BITINT(t)`.
3. `fmt_type_ok` lines 1098, 1115, 1120 test `(pt->t & VT_BTYPE) == VT_BYTE`, ignoring `IS_BITINT(pt->t)`.

Missing condition: `_BitInt` types (`IS_BITINT(...)`) must neither undergo default `char`/`short` promotion nor match standard integer or `char *` format conversions in `fmt_type_ok` / `fmt_int_match`.

## Regression lock
none

## Likely fix
Guard default promotion in `fmt_type_ok` (line 1078) with `!IS_BITINT(t)`, reject `IS_BITINT(t)` in `fmt_int_match`, and reject `IS_BITINT(pt->t)` in the `VT_BYTE` pointer checks at lines 1098, 1115, and 1120.

**Fix complexity:** S
