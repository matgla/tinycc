# A constant `double` to `_Float16` conversion rounds through `float`; the runtime conversion does not

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of gen_cast) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Folding `(_Float16)d` computes `(float)d` first and then the half. A value just above a half-way point becomes an exact tie in float and rounds down. The same value converted at run time (`__truncdfhf2`) rounds up.

## Reproducer
`out/hround.c` (gcc -m32 refuses `_Float16` without -msse2, so the output is stated; x86-64 gcc and clang print it):

```c
// expect: 1.0009765625
// expect: 1.0009765625
#include <stdio.h>
__attribute__((noinline)) float rt(double d) { return (float)(_Float16)d; }
int main(void)
{
  float k = (float)(_Float16)(1.00048828125 + 0.000000000001);
  float r = rt(1.00048828125 + 0.000000000001);
  printf("%.10f\n", (double)k);
  printf("%.10f\n", (double)r);
  return 0;
}
```

tcc -O0, -O1, -O2, -Os: `1.0000000000` / `1.0009765625` (judge verdict `o0`).

## Root cause
Pass: none (front end). `source/frontend/gen/type/cast.c:401-404` (`half_const_as_float`, used by `gen_cast` at line 950): `return (float)sv->c.d;` (and `(float)sv->c.ld`). The comment there says the fold goes the way the runtime does; for double it does not.

Missing condition: a double or long double constant must be rounded to half once.

## Likely fix
A `tcc_double_to_half_bits` (as `tcc_double_to_bf16_bits`) for double and long double sources.

**Fix complexity:** S
