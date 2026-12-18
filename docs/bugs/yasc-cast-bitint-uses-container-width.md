# `yc_need` and `yc_int_bits` use `_BitInt` storage container width instead of `BITINT_WIDTH`

**Status:** open · **Severity:** correctness (missing diagnostic / skipped runtime range check) · **Found:** 2026-12-16 (review of `yc_need`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`yc_int_bits` (`source/frontend/gen/type/yasc_cast.c:98`) returns `type_size((CType *)t, &a) * 8` (the 8/16/32/64-bit storage container width) instead of `BITINT_WIDTH(t)` for `_BitInt` types. Consequently, `yc_need` classifies narrowing `_BitInt` casts within the same container (e.g. `unsigned _BitInt(5)` to `unsigned _BitInt(3)`) as lossless `YC_AS` instead of `YC_INT` (and accepts narrow `_BitInt(17)` as large enough for `cast<addr(...)>`), while `yc_int_range` checks the container's bounds instead of `[0, 2^N - 1]`.

## Reproducer
`out/t_yasc_cast_bitint_diag.c` (`// diag: -Wlifetime`, verdict `o0`):
```c
// diag: -Wlifetime
#pragma yasc
#include <stdio.h>

static unsigned _BitInt(3) narrow_bitint(unsigned _BitInt(5) x)
{
    return cast<as(unsigned _BitInt(3))>(x); // expect-error: needs int
}
```
- Expected: `cast<as(...)>` rejects the narrowing cast and requires `int(...)` (or `trunc(...)`).
- `tcc -O0`: compiles silently with no error on `cast<as(unsigned _BitInt(3))>(x)`.

## Root cause
Pass: none (front end). `source/frontend/gen/type/yasc_cast.c:98-108` (`yc_int_bits`) does not check `IS_BITINT(t->t)` and uses `type_size((CType *)t, &a) * 8` (8 bits for both `_BitInt(5)` and `_BitInt(3)`), causing `yc_int_fits` (called at `yc_need:358`) to return `1`. Similarly, `yc_need:312` checks `type_size(dt, &al) < PTR_SIZE` instead of bit width `< PTR_SIZE * 8`.

Missing condition: `yc_int_bits` must return `BITINT_WIDTH(t->t)` when `IS_BITINT(t->t)`, and `yc_need`'s pointer-to-integer width check (line 312) must compare `yc_int_bits(dt, &uns)` against `PTR_SIZE * 8`.

## Regression lock
None.

## Likely fix
In `source/frontend/gen/type/yasc_cast.c`:
1. In `yc_int_bits(const CType *t, int *uns)`, add `if (IS_BITINT(t->t)) { *uns = (t->t & VT_UNSIGNED) != 0; return BITINT_WIDTH(t->t); }`.
2. In `yc_need` line 312, replace `type_size(dt, &al) < PTR_SIZE` with `yc_int_bits(dt, &al) < PTR_SIZE * 8`.

**Fix complexity:** S
