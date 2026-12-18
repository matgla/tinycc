# `-Wconversion` misses precision loss when converting 64-bit integer constants to `double` or `float`

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `fe_check_conversion`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Converting a 64-bit integer constant that loses precision in `double` (`9007199254740993LL`, `0x123456789abcdef1ULL`) or rounds via `double` to an exact `float` (`0xffffffffffffffffULL`, `0x7fffffffffffffffLL`) produces no `-Wconversion` warning.

## Reproducer
`out/fe_check_conversion_intconst_float.c` (`// diag: -Wconversion`):
```c
// diag: -Wconversion
void test(void)
{
    double d1 = 9007199254740993LL;       // expect-warning: conversion
    double d2 = 0x123456789abcdef1ULL;    // expect-warning: conversion
    float f1 = 0xffffffffffffffffULL;     // expect-warning: conversion
    float f2 = 0x7fffffffffffffffLL;      // expect-warning: conversion
    double d_ok = 9007199254740992LL;
    float f_ok = 16777216;
    (void)d1; (void)d2; (void)f1; (void)f2; (void)d_ok; (void)f_ok;
}
```
| compiler | lines 4-7 | lines 8-9 |
|---|---|---|
| gcc -m32 -Wconversion | warns on all four (`[-Wfloat-conversion]`) | silent |
| clang -m32 -Wconversion | warns on all four (`[-Wimplicit-const-int-float-conversion]`) | silent |
| armv8m-tcc -O0/-O1/-O2/-Os -Wconversion | no warning (judge verdict: `o0`) | silent |

## Root cause
Pass: none (front end, `-Wconversion`). In `source/frontend/gen/type/assign_check.c:fe_check_conversion`:
1. Lines 968-979 handle `dint` and `dbt == VT_FLOAT`, returning at line 979 with no check for `dbt == VT_DOUBLE` (or `long double`), so integer constants > 2^53 converted to `double` never warn.
2. Lines 965-967 first convert the integer constant to `double v`, and line 976 checks `(float)v != v` against that rounded `double`. For constants like `0xffffffffffffffffULL` (rounds in `double` to `2^64`) or `0x7fffffffffffffffLL` (rounds in `double` to `2^63`), `v` is already an exact power of two in `float`, so `(float)v != v` is false even though the original integer value changed.

Missing condition: when converting an integer constant (`fe_int_const(sv)`) to a floating-point type (`float`, `double`, `long double`), `fe_check_conversion` must check whether the exact 64-bit integer value round-trips unchanged through the destination floating-point type.

## Regression lock
none

## Likely fix
For `fe_int_const(sv)` to a floating type (`dbt == VT_FLOAT`, `VT_DOUBLE`, `VT_LDOUBLE`), compare the integer bits (via `uint64_t` if `big` or `int64_t`) against the integer recovered from `(float)` / `(double)` (after checking whether the converted float exceeds `2^63` / `2^64`).

**Fix complexity:** S
