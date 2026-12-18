# `-Wconversion` ignores all conversions involving `_Float16`

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `fe_check_conversion`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Implicit narrowing or precision-losing conversions to or from `_Float16` (`double` -> `_Float16`, `float` -> `_Float16`, `int` -> `_Float16`, `_Float16` -> `int`) produce no `-Wconversion` warning.

## Reproducer
`out/fe_check_conversion_float16.c` (`// diag: -Wconversion`):
```c
// diag: -Wconversion
void test(int i, double d, float fl, _Float16 h)
{
    _Float16 h1 = d;   // expect-warning: conversion
    _Float16 h2 = fl;  // expect-warning: conversion
    _Float16 h3 = i;   // expect-warning: conversion
    int i1 = h;        // expect-warning: conversion
    (void)h1; (void)h2; (void)h3; (void)i1;
}
```
| compiler | lines 4-7 |
|---|---|
| gcc -m32 -msse2 -mfpmath=sse -Wconversion | warns on all four |
| clang -m32 -Wconversion | warns on all four |
| armv8m-tcc -O0/-O1/-O2/-Os -Wconversion | no warning (judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wconversion`). `source/frontend/gen/type/assign_check.c:fe_check_conversion` line 918 returns early unless both `dt` and `sv` satisfy `is_integer_btype` or `is_float`. `is_float()` (`source/frontend/gen/core/predicates.c:28-32`) omits `VT_HALF` (`_Float16`) and `VT_BF16` (`__bf16`), and `fe_mantissa_bits` (line 889) only distinguishes `VT_FLOAT` (24) vs `double` (53).

Missing condition: `fe_check_conversion` must recognize `VT_HALF` (11-bit mantissa) and `VT_BF16` (8-bit mantissa) as floating-point types rather than skipping them at line 918.

## Regression lock
none

## Likely fix
Handle `VT_HALF` and `VT_BF16` in `fe_check_conversion` (a `fe_conv_is_float` helper, `fe_mantissa_bits` returning 11 / 8, and constant/non-constant float narrowing checks).

**Fix complexity:** S
