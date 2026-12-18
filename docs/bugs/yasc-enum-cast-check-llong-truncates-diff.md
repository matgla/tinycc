# `yasc_cast_check_enum` truncates 64-bit `(v - lo)` to 32 bits before checking range in the bitmask path

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `yasc_cast_check_enum`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When `hi - lo < 32`, `yasc_cast_check_enum` casts the 64-bit difference `v - lo` to `unsigned int` before comparing it against `hi - lo`, so a 64-bit integer such as `0x100000000LL` wraps to `0`, matches bit 0 of the enumerator mask, and silently passes `cast<enum(E)>` without trapping.

## Reproducer
`out/yasc_enum_llong.c` (judge verdict: `o0`):
```c
// expect: start
// expect-rc: 1
#pragma yasc
#include <stdio.h>
enum E { A = 0, B = 2 };
__attribute__((noinline)) static int f(long long v) { return cast<enum(enum E)>(v); }
int main(void)
{
    printf("start\n");
    fflush(stdout);
    printf("%d\n", f(0x100000000LL));
    return 0;
}
```
| compiler | output | exit code |
|---|---|---|
| expected | `start` (then trap) | `1` |
| `tcc -O0` | `start\n0` | `0` |

## Root cause
Pass: none (front end / run-time check emission). `source/frontend/gen/op/ubsan.c:yasc_cast_check_enum`, line 1004 (`ubsan_cast(VT_INT | VT_UNSIGNED);`): after computing `(v - lo)` in `ut` (`VT_LLONG | VT_UNSIGNED` for a 64-bit operand), it immediately truncates the difference to 32-bit `unsigned int` (`d`) and performs the `> hi - lo` check on the truncated `d` (lines 1007-1008) instead of comparing the full-width `ut` difference first.

Missing condition: the range check `(v - lo) > (hi - lo)` must be performed in the full-width unsigned promoted type `ut` before truncating `(v - lo)` to 32 bits for the bitmask shift.

## Regression lock
none

## Likely fix
Compute `v - lo` in `ut`, duplicate it, compare `(v - lo) > (unsigned long long)(hi - lo)` in `ut` (`yc_push_int(ut, ...)` + `ubsan_cmp(TOK_UGT)`), and only cast the second copy to `VT_INT | VT_UNSIGNED` for `(v - lo) & 31` in the bitmask shift.

**Fix complexity:** S
