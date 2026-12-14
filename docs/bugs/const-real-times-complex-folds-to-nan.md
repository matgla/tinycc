# A constant `real * _Complex` with an infinite part folds to NaN

**Status:** open · **Severity:** correctness (wrong constant; differs from tcc's own run-time result) · **Found:** 2026-12-07 (function review of gen_opif) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A real operand times a complex one multiplies each part (`2 * (1 + inf i)` = `2 + inf i`). tcc does so at run time,
but a constant pair has the real converted to `(2, 0)` and then uses the four-product formula: `0 * inf` is NaN.

## Reproducer
Program `out/cplxloc.c` (also `out/cplxsign.c` for a static initializer), -O0:
```c
#include <stdio.h>
__attribute__((noinline)) _Complex double mul(_Complex double a, _Complex double b) { return a * b; }
__attribute__((noinline)) void p(double a) { printf("%f\n", a); }
int main(void)
{
  _Complex double c = 2.0 * __builtin_complex(1.0, __builtin_inf());
  _Complex double r = mul(__builtin_complex(2.0, 0.0), __builtin_complex(1.0, __builtin_inf()));
  p(__real__ c);
  p(__real__ r);
  return 0;
}
```
| | output |
|---|---|
| gcc, clang | `2.000000`, `-nan` |
| tcc -O0, -O1 | `-nan`, `-nan` |

Judge: o0. The first line is this bug (C 6.3.1.8: the real operand keeps its type domain, so the product is
`(2*1, 2*inf)`); the second is a complex*complex product, where hosts and tcc agree.

## Root cause
Pass: none (front end). `source/frontend/gen/op/op.c: gen_op` sends a constant pair past `gen_complex_float_mul` (line 1077) and converts the
real operand to complex (line 1336); `source/frontend/gen/op/float.c: gen_opif` lines 110-112 then use the full
formula (its real-operand reads at lines 93/98 never run).
Missing condition: the four-product formula applies only when both source operands are complex.

## Regression lock
none

## Likely fix
Fold the mixed case component-wise before the conversion (in the line 1077 block), as the run-time path does.

**Fix complexity:** M
