# `z * (a && b)` and `z / (a < b)` on complex integers compute from an unmaterialized comparison (`1111902291 0 | 0 0` vs `0 0 | 10 20`)

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-14 (review of `gen_complex_int_arith`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
When a scalar integer operand of `_Complex int` / `_Complex long long` arithmetic is a pending comparison or short-circuit boolean (`VT_CMP`, `VT_JMP`, `VT_JMPI`, such as `a && b` or `a < b`), `gen_complex_int_arith` saves its raw `SValue` into `saved_lhs`/`saved_rhs`, calls `vpop()`, and then re-pushes it multiple times via `PUSH_COMP` for the component operations of `*` and `/`. The first component backpatches or clobbers the comparison/jump state, so later component reads consume uninitialized stack slots or stale flags. Wrong code at `-O0`, `-O1`, `-O2`, `-Os`.

## Reproducer
`/tmp/tinycc-review/cplx_cmp_mul.c`:
```c
#include <stdio.h>
__attribute__((noinline)) _Complex int mul_and(_Complex int z, int a, int b) {
    return z * (a && b);
}
__attribute__((noinline)) _Complex long long div_cmp(_Complex long long z, int a, int b) {
    return z / (a < b);
}
int main(void) {
    _Complex int r = mul_and(3 + 4i, 0, 1);
    _Complex long long q = div_cmp(10LL + 20LLi, 1, 2);
    printf("%d %d | %lld %lld\n", __real__ r, __imag__ r, __real__ q, __imag__ q);
    return 0;
}
```
- `gcc -O2` and `clang -O2 -fsanitize=undefined,address`: `0 0 | 10 20`
- `armv8m-tcc -O0` (QEMU `mps2-an505`): `1111902291 0 | 0 0`
- `armv8m-tcc -O1`, `-O2`, `-Os` (QEMU `mps2-an505`): `268461086 0 | 0 0`

## Root cause
Pass: none (front end). `source/frontend/gen/op/complex.c`, `gen_complex_int_arith`, lines 374-377 and 391:
`saved_lhs = vtop[-1]; saved_rhs = vtop[0]; vpop(); vpop();` saves `VT_CMP`/`VT_JMP` operands unmaterialized, and `PUSH_COMP` re-pushes `sv` via `vpushv(&(sv))` twice for `*` and multiple times for `/`.
(Same bug class in `gen_complex_float_mul` is `complex-mul-pending-compare-scalar.md`.)

Missing condition: a real operand with a pending condition (`(vtop->r & VT_VALMASK) >= VT_CMP`) must be materialized before `saved_lhs`/`saved_rhs` are copied and popped.

## Regression lock
none.

## Likely fix
Before lines 374-375 in `gen_complex_int_arith`, materialize pending condition operands on `vtop[-1]` and `vtop[0]` (`gv(RC_INT)` on each non-constant scalar operand whose `vtop` kind is `>= VT_CMP`).

**Fix complexity:** S
