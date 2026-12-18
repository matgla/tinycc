# `-Warray-bounds=2 -Wno-array-bounds -Wall` leaves `array_bounds_level` at 2

**Status:** open · **Severity:** wrong diagnostic (false warning; level-2 check runs after `-Wno-array-bounds -Wall`) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`-Warray-bounds=2` sets `s->array_bounds_level = 2`, while a subsequent `-Wno-array-bounds` goes through `set_flag` and clears only `s->warn_array_bounds` without resetting `s->array_bounds_level`. A later `-Wall` (or `#pragma GCC diagnostic warning "-Warray-bounds"`) re-enables `s->warn_array_bounds`, causing level-2 IR bounds analysis (`ir/bounds.c`) to run when only level 1 (`-Wall`) was requested.

## Reproducer

`out/p3_stale_ab_level.c` (`// diag: -Warray-bounds=2 -Wno-array-bounds -Wall`):

```c
// diag: -Warray-bounds=2 -Wno-array-bounds -Wall
__attribute__((noinline)) int f(int k)
{
  int a[2] = {1, 2};
  int i = k ? 5 : 6;
  return a[i];
}
int main(void)
{
  return f(1);
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -Warray-bounds=2 -Wno-array-bounds -Wall -c` | no `-Warray-bounds` warning (rc 0) |
| `armv8m-tcc -O0, -O1, -O2, -Os` (judge `o0`) | `6: warning: array subscript [5, 6] is outside array bounds of 'int[2]'` + note (rc 0) |

## Root cause

Pass: none (CLI option parsing; consumed by `source/ir/bounds.c:93`).
In `source/driver/libtcc.c`:
- `set_level_flag` (lines 4483-4510) handles `-Warray-bounds` (`array_bounds_level = 1`) and `-Warray-bounds=N` (`array_bounds_level = N`), returning `0` for `-Wno-array-bounds` and `-Wall`.
- `set_flag` (lines 4552-4562) handles `-Wno-array-bounds` by clearing `warn_array_bounds = 0` without touching `array_bounds_level`, and handles `-Wall` by setting `warn_array_bounds |= WARN_ON` while `array_bounds_level` is still 2.
- `tcc_ir_ab_active` (`source/ir/bounds.c:93`) checks `s1->array_bounds_level >= 2 && ((s1->warn_array_bounds & WARN_ON) || ...)`.

Missing condition: `-Wno-array-bounds` (and enabling `-Wall` when `array_bounds_level == 0`) must keep `array_bounds_level` consistent with the disabled/level-1 state instead of retaining an earlier `=2`.

## Regression lock

none

## Likely fix

Handle `-Wno-array-bounds` in `set_level_flag` (clearing `s->array_bounds_level = 0` and `*w = 0`), and when `-Wall` enables `warn_array_bounds` while `array_bounds_level == 0`, set `array_bounds_level = 1`.

**Fix complexity:** S
