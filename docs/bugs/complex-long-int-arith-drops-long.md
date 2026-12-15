# `+ - * /` on `_Complex long` returns `_Complex int`, dropping `VT_LONG`

**Status:** open · **Severity:** correctness (wrong result type / `_Generic` selects wrong branch, every level) · **Found:** 2026-12-14 (review of `gen_complex_int_arith`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
`gen_complex_int_arith` builds the promoted element type from `bt = VT_INT` (or `VT_LLONG`) and omits `VT_LONG`, so every binary `+`, `-`, `*`, `/` with `_Complex long` operands (including `_Complex long + long`) produces type `_Complex int` instead of `_Complex long`.

## Reproducer
`/tmp/tinycc-review/cplx_long.c`:
```c
void f(_Complex long a, _Complex long b, long c) {
    _Static_assert(_Generic(a + b, _Complex long: 1, default: 0), "add");
    _Static_assert(_Generic(a - b, _Complex long: 1, default: 0), "sub");
    _Static_assert(_Generic(a * b, _Complex long: 1, default: 0), "mul");
    _Static_assert(_Generic(a / b, _Complex long: 1, default: 0), "div");
    _Static_assert(_Generic(a + c, _Complex long: 1, default: 0), "add scalar");
}
```
- `gcc -c` and `clang -c`: `rc=0` (all 5 `_Static_assert`s pass).
- `armv8m-tcc -ccompat -O0 -c`: all 5 `_Static_assert`s fail (`add`, `sub`, `mul`, `div`, `add scalar`).

## Root cause
Pass: none (front end). `source/frontend/gen/op/complex.c`, `gen_complex_int_arith`:
- Lines 351-357 compute `bt = VT_INT` when neither operand is `VT_LLONG`, ignoring `(t1 | t2) & VT_LONG` (on ILP32 ARM, `long` is `VT_INT | VT_LONG`).
- Lines 364 (`elem_type.t`) and 534 (`result.type.t`) construct types from `bt | ...` without `VT_LONG`.
(Sibling bug in `gen_complex_float_arith` is `complex-add-result-drops-long-double-type.md`.)

Missing condition: when `bt == VT_INT` and either operand carries `VT_LONG`, `VT_LONG` must be preserved in `elem_type.t` and `result.type.t` (with the usual arithmetic conversion rules for signedness when mixing `unsigned int` and `long` on ILP32/LP64).

## Regression lock
none.

## Likely fix
Compute `is_long = (bt == VT_INT) && ((t1 | t2) & VT_LONG);` (handling `PTR_SIZE == 4` conversion rules when `unsigned int` meets `signed long`) and include `(is_long ? VT_LONG : 0)` in `elem_type.t` and `result.type.t` (`complex.c:364, 534`).

**Fix complexity:** S
