# Constant `_Complex` cast to `_Bool` and `condition_3way` misclassify real-nonzero and integer-complex constants

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `condition_3way`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Casting a constant `_Complex` value to `_Bool` (`(_Bool)z`) or using it in `&&`, `||`, or `?:` (`condition_3way`) produces the wrong truth value at `-O0` (and all optimization levels, since the frontend folds it):
- A floating `_Complex` constant with nonzero real part (`__builtin_complex(1.0, 0.0)`, `__builtin_complex(1.0f, 0.0f)`) converts to `0` (`false`), causing `(_Bool)z` to evaluate to `0`, `z || x` to drop `z`, and `z ? a : b` to take the false arm.
- An integer `_Complex` constant whose real part is not `0` or `1` (`2 + 0i`) converts to its raw real part (`2`) instead of `1`, causing `(_Bool)(2 + 0i)` to evaluate to `2`, `(2 + 0i) && x` to short-circuit to `0`, and `(2 + 0i) ? a : b` to evaluate both arms.
- Both floating and integer `_Complex` constants ignore the imaginary part (`(_Bool)(0 + 1i)` is `0`).

Unlike `docs/bugs/complex-to-bool-cast-tests-real-part-only.md` (runtime `gen_cast_complex_runtime`) and `docs/bugs/complex-condition-test-gen-real-part-only.md` (`tcc_ir_codegen_test_gen`), this affects constant `_Complex` values in `gen_cast` and `condition_3way` even when the real part is nonzero.

## Reproducer
`out/c3w_repro.c`:
```c
#include <stdio.h>

__attribute__((noinline)) int f_cd_or(int x) {
  return __builtin_complex(1.0, 0.0) || x;
}

__attribute__((noinline)) int f_ci_and(int x) {
  return (2 + 0i) && x;
}

__attribute__((noinline)) int f_ci_cond(int *side) {
  return (2 + 0i) ? (*side += 1, 10) : (*side += 100, 20);
}

__attribute__((noinline)) int f_bool(void) {
  int a = (_Bool)__builtin_complex(1.0, 0.0);
  int b = (_Bool)__builtin_complex(1.0f, 0.0f);
  int c = (_Bool)(2 + 0i);
  int d = (_Bool)(0 + 1i);
  return a * 1 + b * 2 + c * 4 + d * 8;
}

int main(void) {
  int s = 0;
  int r3 = f_ci_cond(&s);
  printf("%d %d %d %d %d\n", f_cd_or(0), f_ci_and(1), r3, s, f_bool());
  return 0;
}
```

| build | output |
|---|---|
| gcc -O2, clang -O2, clang ASan+UBSan (host) | `1 1 10 1 15` |
| tcc -O0 (QEMU) | `0 0 10 101 8` |

Pass: none (front end). In the IR dump (`-O1` after `uninit_ub`), `f_cd_or` already starts as `CMP P0,#0; T0 <-- (cond=0x95); RETURNVALUE T0`.

## Root cause
- `source/frontend/gen/type/cast.c`, `gen_cast`, lines 913-925 (constant floating `_Complex` to real scalar): when `dst_bt == VT_BOOL`, the `else` branch at line 921 writes `(long double)(double)src_real` into `vtop->c.ld` instead of `(src_real != 0 || src_imag != 0)` into `vtop->c.i`. For `1.0 + 0.0i`, `vtop->c.ld` is `0x3ff0000000000000`, so `(int)vtop->c.i` is `0`.
- `source/frontend/gen/type/cast.c`, `gen_cast`, lines 823-832 (constant integer `_Complex` to integer scalar): extracts `vtop->c.i = vtop->c.i & src_mask;` and jumps to `goto done` without converting to `0` or `1` when `dst_bt == VT_BOOL` and without testing the imaginary part. For `2 + 0i`, `vtop->c.i` remains `2`.
- `source/frontend/gen/expr/cond.c`, `condition_3way`, lines 34-40: duplicates `vtop`, calls `gen_cast_s(VT_BOOL)`, and returns `c = vtop->c.i` assuming `c` is in `{0, 1}`. Receiving `2` causes `expr_landor` (`cond.c:64`) to see `c != 1` (false for `&&`) and `expr_cond_ternary` (`cond.c:198,231`) to miss both `c == 0` and `c == 1`, leaving `nocode_wanted` unset on both arms.

Missing condition: `gen_cast` for a constant `_Complex` with destination `VT_BOOL` must compute `(real != 0 || imag != 0)` as an integer `0` or `1` in `vtop->c.i` (and `condition_3way` relies on `gen_cast_s(VT_BOOL)` returning strictly `0` or `1`).

## Regression lock
none

## Likely fix
In `source/frontend/gen/type/cast.c`:
1. In the constant integer `_Complex -> scalar` branch (line 823), when `(type->t & VT_BTYPE) == VT_BOOL`, compute `imag_val` as in lines 817-818 and set `vtop->c.i = (real_val != 0 || imag_val != 0);`.
2. In the constant floating `_Complex -> scalar` branch (line 913), handle `dst_bt == VT_BOOL` by setting `vtop->c.i = (src_real != 0.0L || src_imag != 0.0L);` instead of writing `vtop->c.ld`.

**Fix complexity:** S
