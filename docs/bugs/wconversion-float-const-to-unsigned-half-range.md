# `-Wconversion` false-warns on exact float constants converted to unsigned integers in `[2^(n-1), 2^n - 1]`

**Status:** open · **Severity:** wrong diagnostic (false `-Wconversion` warning) · **Found:** 2026-12-16 (review of `fe_check_conversion`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Converting an exact in-range floating-point constant in `[2^(n-1), 2^n - 1]` to an `n`-bit unsigned integer (`unsigned char uc = 200.0;`, `unsigned short us = 40000.0;`, `unsigned int ui = 3000000000.0;`, `unsigned long long ull = 9223372036854775808.0;`) emits a false `-Wconversion` warning.

## Reproducer
`out/fe_check_conversion_float_unsigned.c` (`// diag: -Wconversion`):
```c
// diag: -Wconversion
void test(void)
{
    unsigned char uc = 200.0;
    unsigned short us = 40000.0;
    unsigned int ui = 3000000000.0;
    unsigned long long ull = 9223372036854775808.0;
    (void)uc; (void)us; (void)ui; (void)ull;
}
```
| compiler | lines 4-7 |
|---|---|
| gcc -m32 -Wconversion | silent |
| clang -m32 -Wconversion | silent |
| armv8m-tcc -O0/-O1/-O2/-Os -Wconversion | warns on all four (`changes value from '200' to '0'`, ..., `'9.2233720368547758e+18' to '0'`; judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wconversion`). `source/frontend/gen/type/assign_check.c:fe_check_conversion` line 971 computes:
`double lo = du ? 0.0 : -ldexp(1.0, n - 1), hi = ldexp(1.0, n - du);`
Subtracting `du` (`1` when unsigned, `0` when signed) instead of `!du` sets `hi` to `2^(n-1)` for unsigned types (half the unsigned range) and `2^n` for signed types. Additionally, line 972 tests `v != (double)(int64_t)v`, which fails for `unsigned long long` values in `[2^63, 2^64)`.

Missing condition: the upper bound `hi` for an `n`-bit integer destination must be `ldexp(1.0, n - !du)` (`2^n` for unsigned, `2^(n-1)` for signed), and integer truncation check for `du && n == 64` must cast `v` to `uint64_t` rather than `int64_t`.

## Regression lock
none

## Likely fix
Change `n - du` to `n - !du` at line 971, compare `v != (double)(uint64_t)v` when `du && n == 64` (and format with `%llu` when `du`), and avoid casting out-of-range `v` to `int64_t` at line 972 before checking `v < lo || v >= hi`.

**Fix complexity:** S
