# `-Wformat` accepts `_Complex char *` for `%s` and `scanf` `%hhd`/`%s`

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `fmt_type_ok`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`fmt_type_ok` checks `(pt->t & VT_BTYPE) == VT_BYTE` without rejecting `VT_COMPLEX` (or `VT_VECTOR`), so `_Complex char *` is silently accepted for `printf("%s", ...)` and `scanf("%hhd", ...)` / `scanf("%s", ...)`.

## Reproducer
`out/fmt_type_ok_cplx_char.c` (`// diag: -Wformat`):
```c
// diag: -Wformat
int myp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int mys(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));

void test(_Complex char *ccp)
{
    myp("%s", ccp);   // expect-warning: format
    mys("%hhd", ccp); // expect-warning: format
    mys("%s", ccp);   // expect-warning: format
}
```
| compiler | lines 7, 8, 9 |
|---|---|
| gcc -m32 -Wformat | warns on all three (`expects argument of type 'char *'` / `'signed char *'`, `argument 2 has type '_Complex char *'`) |
| clang -m32 -Wformat | warns on all three (`format specifies type 'char *' but the argument has type '_Complex char *'`) |
| armv8m-tcc -O0/-O1/-O2/-Os -Wformat | no warning (judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wformat`). In `source/frontend/gen/expr/attr_checks.c`, `fmt_type_ok` lines 1098 (`printf` `case 's'`), 1114-1115 (`scanf` `lm == LM_HH`), and 1120 (`scanf` `case 's'`) test `(pt->t & VT_BTYPE) == VT_BYTE` directly without checking `!(pt->t & (VT_VECTOR | VT_COMPLEX))` (unlike `fmt_int_match` at line 1055).

Missing condition: a pointed-to `VT_BYTE` type matched against `%s`/`%c`/`%[` or `%hh` must not have `VT_COMPLEX` or `VT_VECTOR`.

## Regression lock
none

## Likely fix
Reject `pt->t & (VT_VECTOR | VT_COMPLEX)` in `fmt_type_ok` at lines 1098, 1115, and 1120 (or route `lm == LM_HH` through a helper that checks `!(t & (VT_VECTOR | VT_COMPLEX))`).

**Fix complexity:** S
