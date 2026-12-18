# `yc_need` rejects all `_Float16` and `__bf16` conversions with `"no such conversion"`

**Status:** open · **Severity:** correctness (valid yasc program rejected) · **Found:** 2026-12-16 (review of `yc_need`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`yc_need` (`source/frontend/gen/type/yasc_cast.c`) identifies floating-point types with `yc_is_flt` (`is_float(t->t)`), which returns `0` for `VT_HALF` (`_Float16`) and `VT_BF16` (`__bf16`). As a result, any `cast<...>` involving `_Float16` or `__bf16` (such as `cast<as(double)>(h)`) is rejected with `error: cast<>: '_Float16' to 'double': no such conversion`.

## Reproducer
`out/t_yasc_cast_float16.c` (`// diag: -Wlifetime`, verdict `o0`):
```c
// diag: -Wlifetime
#pragma yasc

static void test_flt16(_Float16 h)
{
    double d = cast<as(double)>(h);
    (void)d;
}

int main(void)
{
    test_flt16(1.0f16);
    return 0;
}
```
- `tcc -O0`: `6: error: cast<>: '_Float16' to 'double': no such conversion`.

## Root cause
Pass: none (front end). `source/frontend/gen/type/yasc_cast.c:76-79` (`yc_is_flt`) delegates to `is_float(t->t)` (`source/frontend/gen/core/predicates.c:28-32`), which excludes `VT_HALF` and `VT_BF16`, and `yc_mant` (`yasc_cast.c:136-147`) only handles `VT_FLOAT` (24), `VT_DOUBLE` (53), and `LDOUBLE` (53/64) — omitting 11 for `VT_HALF` and 8 for `VT_BF16`.

Missing condition: `yc_is_flt` must include `VT_HALF` and `VT_BF16` (without `VT_VECTOR | VT_COMPLEX`), and `yc_mant` must return `11` for `VT_HALF` and `8` for `VT_BF16`.

## Regression lock
None.

## Likely fix
Update `yc_is_flt` in `yasc_cast.c:78` to `(is_float(t->t) || yc_bt(t) == VT_HALF || yc_bt(t) == VT_BF16) && !(t->t & (VT_VECTOR | VT_COMPLEX))`, add `VT_HALF` (11) and `VT_BF16` (8) cases to `yc_mant`, and compare floating precision cleanly in `yc_need:379` (note `VT_HALF` and `VT_BF16` have equal 2-byte size but different formats).

**Fix complexity:** S
