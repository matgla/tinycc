# `-Warray-bounds`: `ab_in_type` ignores `_BitInt(N)` width and misses out-of-bounds loop access

**Status:** open · **Severity:** wrong diagnostic (missing warning at `-Warray-bounds` and `-Warray-bounds=2`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`ab_in_type` narrows loop-initializer constants using the storage container width (`VT_BYTE`, `VT_SHORT`, `VT_INT`, `VT_LLONG`) instead of `BITINT_WIDTH(t)` when `IS_BITINT(t)` is true. For `unsigned _BitInt(4) i = 20;`, `20` wraps to `4` in C23, so `for (unsigned _BitInt(4) i = 20; i <= 5; i++)` executes `i = 4, 5` and accesses `a[5]` out of bounds on `int a[5]`, yet `ab_in_type` returns `20 > 5` and suppresses the warning at every `-O` level.

## Reproducer
`out/t04_narrow_bitint.c` (`// diag: -Warray-bounds`, judge verdict `o0`; also `out/t17_lvl2_missed.c` at `-Warray-bounds=2`, verdict `o0`):
```c
// diag: -Warray-bounds
void test_bitint_wrap_init(void) {
  int a[5];
  for (unsigned _BitInt(4) i = 20; i <= 5; i++) {
    a[i] = 1; // expect-warning: above array bounds
  }
}
```
| compiler / level | output (`-Warray-bounds` / `-Warray-bounds=2`) |
|---|---|
| host (`gcc` / `clang`) | `5: warning: above array bounds` |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | *(no warning)* |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c`, every `-O` level).
In `ab_in_type` (lines 1811-1820), `bits` is derived solely from `t & VT_BTYPE` (`8` for `VT_BYTE`), ignoring `IS_BITINT(t)` (`BITINT_WIDTH(t)` = `4`). `objsize_for_phase` (line 1893) gets `c0 = 20`, sees `c0 > l->max` (`20 > 5`), and exits to `out`.

Missing condition: when `IS_BITINT(t)` holds, `ab_in_type` must mask and sign-extend at `BITINT_WIDTH(t)` bits (`bitint_value((uint64_t)v, t)`) rather than the storage container width.

## Regression lock
none

## Likely fix
At the start of `ab_in_type`, if `IS_BITINT(t)`, return `(long long)bitint_value((uint64_t)v, t)` (with `t & VT_UNSIGNED` deciding sign-extension).

**Fix complexity:** S
