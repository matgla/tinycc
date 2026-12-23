# The device tcc reads the decimal DBL_MAX 3 ulp low (libc strtod is not correctly rounded)

**Status:** open · **Severity:** correctness (wrong constant in code compiled on the device) · **Found:** 2026-12-24 (self-host fixpoint)

## Summary
tcc parses a decimal floating literal with `strtod` (`source/frontend/tccpp.c`, `parse_number`). On the target that is
YasOS libc's, which is not correctly rounded for huge magnitudes, so the native compiler and the host cross compile the
same source to different constants. Any on-device program using `DBL_MAX` spelled in decimal is affected.

## Reproducer
```c
double a(void) { return 1.7976931348623157e308; }
double e(void) { return 1.7976931348623155e308; }
```
| literal | host cross | native tcc (mps3-an524 guest) |
|---|---|---|
| `1.7976931348623157e308` | `0x7fefffffffffffff` | `0x7feffffffffffffc` |
| `1.7976931348623155e308` | `0x7feffffffffffffe` | `0x7feffffffffffffc` |

`2.2250738585072014e-308`, `2.220446049250313e-16` and `0.1` agree.

## Root cause
libs/libc's decimal `strtod` accumulates rounding error while scaling by the exponent.

## Likely fix
Make `strtod` correctly rounded in libs/libc (big-integer comparison of the candidate, or Eisel-Lemire with a
fallback). tcc's own sources write such constants in hex meanwhile (`gen/op/float.c`, `cplx_const_divide`).

**Fix complexity:** M
