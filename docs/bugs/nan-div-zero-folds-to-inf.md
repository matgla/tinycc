# A constant `NaN / 0.0` in a static initializer folds to infinity

**Status:** open · **Severity:** correctness (wrong constant) · **Found:** 2026-12-07 (function review of gen_opif) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the divisor is zero and a constant is wanted, `gen_opif` builds the result by hand: NaN if the dividend is zero,
otherwise infinity. A NaN dividend is "otherwise".

## Reproducer
Program `out/nan0.c`, every level including -O0:
```c
#include <stdio.h>
static double a = __builtin_nan("") / 0.0;
static float b = __builtin_nanf("") / 0.0f;
static double c = (0.0 / 0.0) / 0.0;
int main(void)
{
  printf("%d\n", a != a);
  printf("%d\n", b != b);
  printf("%d\n", c != c);
  return 0;
}
```
| | output |
|---|---|
| gcc, clang | `1 1 1` |
| tcc -O0, -O1, -O2 | `0 0 0` |

Judge: o0. The fold runs only when a constant is wanted (`CONST_WANTED`, line 251); at run time the same division gives NaN.

## Root cause
Pass: none (front end constant folding). `source/frontend/gen/op/float.c: gen_opif`, line 256 (`if (f1 == 0.0)`).
Missing condition: the infinity result applies only when the dividend is not a NaN.

## Regression lock
none

## Likely fix
`if (f1 == 0.0 || f1 != f1) y.u = 0x7fc00000;`

**Fix complexity:** S
