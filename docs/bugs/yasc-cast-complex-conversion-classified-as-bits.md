# `yc_need` classifies non-identical `_Complex` conversions as `YC_BITS`, making `_Complex float` to `_Complex double` impossible in yasc

**Status:** open · **Severity:** correctness (valid conversion rejected in yasc) · **Found:** 2026-12-16 (review of `yc_need`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`yc_need` (`source/frontend/gen/type/yasc_cast.c:331`) lumps `(s.t | dt->t) & (VT_VECTOR | VT_COMPLEX)` together with `VT_STRUCT` and returns `YC_BITS` whenever `!compare_types(&s, dt, 1)`. For `_Complex float` to `_Complex double`, `cast<as(_Complex double)>(cf)` says `needs cast<bits(_Complex double)>`, and `cast<bits(_Complex double)>(cf)` is then rejected because the sizes differ (8 vs 16 bytes), leaving no valid yasc cast for widening/converting complex types.

## Reproducer
1. `out/t_yasc_cast_complex.c`: `cast<as(_Complex double)>(cf)` -> `error: cast<as(double _Complex)>: 'float _Complex' to 'double _Complex' needs cast<bits(double _Complex)>`.
2. `out/t_yasc_cast_complex2.c` (`// diag: -Wlifetime`, verdict `same` for the size-mismatch error):
```c
// diag: -Wlifetime
#pragma yasc

static double cf_to_cd(_Complex float cf)
{
    _Complex double cd = cast<bits(_Complex double)>(cf); // expect-error: is not the same size
    return __real__ cd;
}
```

## Root cause
Pass: none (front end). `source/frontend/gen/type/yasc_cast.c:331-338` (`yc_need`) treats all non-identical `VT_COMPLEX` conversions as `YC_BITS` (bitwise reinterpretation) instead of value conversions (`YC_AS` / `YC_FLOAT` / `YC_INT`).

Missing condition: `yc_need` must classify value conversions involving `VT_COMPLEX` (e.g. `_Complex float` to `_Complex double`, real scalar to `_Complex`, `_Complex` to scalar) according to their base scalar types (`YC_AS` when lossless, `YC_FLOAT`/`YC_INT` when lossy), reserving `YC_BITS` for structs/vectors (or explicit same-size `cast<bits(...)>`).

## Regression lock
None.

## Likely fix
Handle `VT_COMPLEX` separately from `VT_STRUCT`/`VT_VECTOR` in `yc_need` (and permit `YC_COMPLEX` or `YC_AS`/`YC_FLOAT`/`YC_INT` in `yc_apply`), falling back to `YC_BITS` only when sizes match and `bits(...)` is requested.

**Fix complexity:** M
