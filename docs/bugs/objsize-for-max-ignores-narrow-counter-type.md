# `-Warray-bounds`: `objsize_for_phase` ignores narrow counter type limits and emits false positives

**Status:** open · **Severity:** wrong diagnostic (false warning at `-Warray-bounds` and `-Warray-bounds=2`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`objsize_for_phase` caps `l->max` only at `0x7fffffff`, without checking the maximum representable value of `l->isym->type.t`. When a loop uses an `unsigned char` or narrow `unsigned _BitInt(N)` counter against a larger constant (e.g. `unsigned char i <= 260` on `int a[260]`), the counter wraps before reaching `l->max`, so every `a[i]` access is in bounds, yet TCC emits a false `-Warray-bounds` warning at every `-O` level.

## Reproducer
`out/t06_narrow_wrap.c` (`// diag: -Warray-bounds`, judge verdict `o0`; also `out/t18_lvl2_fp.c` at `-Warray-bounds=2`, verdict `o0`):
```c
// diag: -Warray-bounds
volatile int sink;
void test_uchar_wrap(void) {
  int a[260];
  for (unsigned char i = 0; i <= 260; i++) {
    a[i] = i;
    sink = a[i];
  }
}

void test_bitint_wrap(void) {
  int a[20];
  for (unsigned _BitInt(4) i = 0; i <= 20; i++) {
    a[i] = (int)i;
    sink = a[i];
  }
}
```
| compiler / level | output (`-Warray-bounds` / `-Warray-bounds=2`) |
|---|---|
| host (`gcc` / `clang`) | *(no warning)* |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | `6, 7: warning: array subscript 260 is above array bounds of 'int[260]'`; `14, 15: warning: array subscript 20 is above array bounds of 'int[20]'` |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c`, every `-O` level).
In `objsize_for_phase` (line 1894), the upper-bound guard checks `l->max > 0x7fffffff`, assuming `l->isym` can hold up to `INT_MAX`, rather than checking the maximum value of `l->isym->type.t` (`255` for `unsigned char`, `15` for `unsigned _BitInt(4)`, `65535` for `unsigned short`, etc.).

Missing condition: `l->max` must fit in the representable range of `l->isym->type.t` (otherwise the counter wraps or overflows before reaching `l->max`).

## Regression lock
none

## Likely fix
Compute the maximum representable value of `l->isym->type.t` (accounting for signedness, container width, and `IS_BITINT`) and `goto out` if `l->max` exceeds it.

**Fix complexity:** S
