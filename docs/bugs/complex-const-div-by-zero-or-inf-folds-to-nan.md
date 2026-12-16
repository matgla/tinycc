# A constant `_Complex float` division by zero or by infinity folds to NaN

**Status:** open · **Severity:** correctness (wrong constant; differs from tcc's own run-time result) · **Found:** 2026-12-16 (function review of gen_opif) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
The fold divides with the textbook formula `(a*conj(b)) / (c*c + d*d)`. A zero divisor gives `0/0` and an
infinite one `inf/inf`. At run time `__divsc3` handles both. It happens for a real divisor too (`z / 0.0f`),
since `gen_op` promotes it to `(r, 0)` first.
An infinite divisor is ordinary arithmetic. A zero divisor is defined only by Annex F/G, but tcc's own run time
gives infinity there. This is not the rejected Annex G multiplication case: here the fold and the run time disagree.

## Reproducer
`out/cdivzero.c`:
```c
#include <stdio.h>
__attribute__((noinline)) void p(float v) { printf("%d %d\n", __builtin_isinf(v) != 0, __builtin_isnan(v) != 0); }
int main(void)
{
  _Complex float a = __builtin_complex(1.0f, 1.0f) / __builtin_complex(0.0f, 0.0f);
  _Complex float b = __builtin_complex(1.0f, 1.0f) / 0.0f;
  p(__real__ a);
  p(__real__ b);
  p(__imag__ b);
  return 0;
}
```
`out/cdivinf.c`: `(1+1i) / __builtin_inff()` and `(1+1i) / (inf+0i)`, real and imaginary parts.

| | cdivzero | cdivinf |
|---|---|---|
| gcc, clang | `1 0` (3 lines) | `0.000000` (4 lines) |
| tcc -O0, -O1, -O2, -Os | `0 1` (3 lines) | `-nan` (4 lines) |

Judge: o0 for both (`out/lv_dz.c`, `out/lv_di.c`: no level differs from the wrong output). `out/ctl2.c`: the
same divisions on parameters give `inf` / `0.000000` at run time, as the hosts do.

## Root cause
`source/frontend/gen/op/float.c:gen_opif`, lines 114-120: no test of the divisor. The scalar path has one
(line 242) and the fold's `long double` formula does not do what `__divsc3` does.

Missing condition: the formula is used only for a finite, nonzero divisor (and a finite result); otherwise
the division is left to run time, or folded as `__divsc3` computes it.

## Regression lock
none

## Likely fix
In the `'/'` case, `goto general_case` when `denom` is zero or not finite, or any part is not finite, and
`!CONST_WANTED`; apply the Annex G recovery for static initializers. Check that the general path accepts two
constant complex-float operands.

**Fix complexity:** S
