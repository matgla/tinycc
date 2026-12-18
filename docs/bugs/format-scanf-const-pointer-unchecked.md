# `-Wformat` does not warn when `scanf` or `printf %n` writes through a `const` pointer

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `fmt_type_ok`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Passing a pointer to a `const`-qualified object (`const int *`, `const char *`, `void * const *`) to `scanf` (`%d`, `%s`, `%p`) or `printf("%n", ...)` produces no `-Wformat` warning.

## Reproducer
`out/fmt_type_ok_scanf_const.c` (`// diag: -Wformat`):
```c
// diag: -Wformat
int myp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int mys(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));

void test(const int *cip, const char *ccp, void * const *vcpp)
{
    mys("%d", cip);   // expect-warning: format
    mys("%s", ccp);   // expect-warning: format
    mys("%p", vcpp);  // expect-warning: format
    myp("%n", cip);   // expect-warning: format
}
```
| compiler | lines 7-10 |
|---|---|
| gcc -m32 -Wformat | warns on all four (`writing into constant object (argument 2)`) |
| clang -m32 -Wformat | warns on all four (`format specifies type '...' but the argument has type '... const ...'`) |
| armv8m-tcc -O0/-O1/-O2/-Os -Wformat | no warning (judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wformat`). In `source/frontend/gen/expr/attr_checks.c:fmt_type_ok`, the `scanf` switch (lines 1107-1129) and `int_pointer:` (lines 1111-1116) inspect `pt->t` without checking `pt->t & VT_CONSTANT`. (Printf `%n` additionally falls out of the printf switch at line 1130, covered by `format-printf-n-argument-type-unchecked.md`.)

Missing condition: for `scanf` (non-suppressed) and `printf %n` pointer arguments, `fmt_type_ok` must reject a pointee with `VT_CONSTANT`.

## Regression lock
none

## Likely fix
In `fmt_type_ok` (after resolving `pt` for `scanf` and `printf %n`, or per conversion), reject when `pt && (pt->t & VT_CONSTANT)`.

**Fix complexity:** S
