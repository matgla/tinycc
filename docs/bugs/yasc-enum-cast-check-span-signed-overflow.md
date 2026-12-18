# `yasc_cast_check_enum` overflows `hi - lo` in `long long`, falsely trapping valid enumerators

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `yasc_cast_check_enum`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`yasc_cast_check_enum` computes `hi - lo` as a signed `long long` at lines 986 and 994. When `lo < 0` and `hi - lo > LLONG_MAX` (e.g. `lo = -1`, `hi = 0x7fffffffffffffffLL`), `hi - lo` wraps to `LLONG_MIN < 32`, enters the 32-bit bitmask path with `(unsigned long long)(hi - lo)` truncated to `0`, and traps on valid enumerators such as `10` and `0x7fffffffffffffffLL`.

## Reproducer
`out/yasc_enum_overflow2.c` (judge verdict: `o0`):
```c
// expect: a=10 c=9223372036854775807
// expect-rc: 0
#pragma yasc
#include <stdio.h>
enum E { A = 10, B = -1, C = 0x7fffffffffffffffLL };
__attribute__((noinline)) static long long f(long long v) { return cast<enum(enum E)>(v); }
int main(void)
{
    printf("a=%lld c=%lld\n", f(10), f(0x7fffffffffffffffLL));
    return 0;
}
```
| compiler | output | exit code |
|---|---|---|
| expected | `a=10 c=9223372036854775807` | `0` |
| `tcc -O0` | (empty — trapped) | `1` |

## Root cause
Pass: none (front end / run-time check emission). `source/frontend/gen/op/ubsan.c:yasc_cast_check_enum`, lines 986 and 994: `hi - lo` is signed `long long` arithmetic, which overflows when `hi > LLONG_MAX + lo`, wrapping to a negative value (`LLONG_MIN`) that satisfies `hi - lo < 32` (line 994) and enters the bitmask path with a truncated `hi - lo` of `0` (line 1007) and UB shifts `vals[i] - lo` (line 999).

Missing condition: the span `hi - lo` must be computed in unsigned 64-bit arithmetic `(unsigned long long)hi - (unsigned long long)lo` and compared unsigned (`span < 32`).

## Regression lock
none

## Likely fix
Compute `unsigned long long span = (unsigned long long)hi - (unsigned long long)lo;` once, guard the contiguous check with `span + 1 == (unsigned long long)distinct` (handling `span == ~0ULL` separately so `span + 1` doesn't wrap to `0`), and guard the bitmask branch with `span < 32`.

**Fix complexity:** S
