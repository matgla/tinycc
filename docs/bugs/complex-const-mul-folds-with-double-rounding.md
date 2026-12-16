# A constant `_Complex double` product is rounded twice (long double, then double)

**Status:** open · **Severity:** correctness (wrong constant, 1 ulp; differs from tcc's own run-time result) · **Found:** 2026-12-16 (function review of gen_opif) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
The complex constant fold in `gen_opif` computes in the host's `long double` (80-bit on x86) and
`cplx_const_set` rounds to `double` afterwards. The scalar fold below it was fixed for exactly this
(comment at lines 216-223), the complex path was not.

Only a tcc whose host `long double` is wider than `double` (the x86 cross) does this.

## Reproducer
`out/cmulround.c`:
```c
#include <stdio.h>
__attribute__((noinline)) void p(double v) { printf("%a\n", v); }
int main(void)
{
  _Complex double c = __builtin_complex(0x1.27365a6456ba5p+0, 0.0) * __builtin_complex(0x1.63fdaf7759a4fp+0, 0.0);
  _Complex double d = __builtin_complex(0x1.9dc6db51c7e3ep+0, 0.0) * __builtin_complex(0x1.38a962921b56bp+0, 0.0);
  p(__real__ c);
  p(__real__ d);
  return 0;
}
```
| | output |
|---|---|
| gcc, clang | `0x1.9a84ea6842dcdp+0`, `0x1.f95c22e4bc293p+0` |
| tcc -O0, -O1, -O2, -Os | `0x1.9a84ea6842dccp+0`, `0x1.f95c22e4bc292p+0` |

Judge: o0 (`out/lv_cmul.c` states the wrong output and no level differs from it). `out/cmulrt.c` shows that
tcc's run-time `mr(a, b)` on the same values gives the `...dcd` / `...293` results.

## Root cause
`source/frontend/gen/op/float.c:gen_opif`, lines 86 and 102-120: `r1, i1, r2, i2, rr, ri` are `long double`
and every operation is done at that precision.

Missing condition: each operation of a complex fold is rounded to the element type (`double`, `float`), as
the scalar fold at lines 227-265 does.

## Regression lock
none

## Likely fix
Do each `+ - *` of the complex path in the element type when `bt` is `VT_DOUBLE` or `VT_FLOAT`.

**Fix complexity:** S
