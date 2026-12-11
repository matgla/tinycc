/* C23 Annex X: _Float32 is float, _Float64 and _Float32x are double on Arm;
 * literal suffixes f32 / f64 / f32x and the <float.h> FLT32_* / FLT64_* /
 * FLT32X_* macros (docs/bugs/float32-float64-types-missing.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#define __STDC_WANT_IEC_60559_TYPES_EXT__ 1
#include <float.h>
#include <stdio.h>

_Float32 a = 1.5f32;
_Float64 b = 2.25f64;
_Float32x c = 3.0F32x;

_Float32 half32(_Float32 x) { return x / 2; }
_Float64 mul64(_Float64 x, _Float32x y) { return x * y; }

int main(void)
{
  printf("%u %u %u\n", (unsigned)sizeof a, (unsigned)sizeof b, (unsigned)sizeof c);
  printf("%d %d %d\n", FLT32_MANT_DIG, FLT64_MANT_DIG, FLT32X_MANT_DIG);
  printf("%d %d\n", (int)((a + b + c) * 4), (int)(half32(a) * 4));
  printf("%d\n", (int)(mul64(b, c) * 100));
  printf("%d\n", FLT32_MAX == FLT_MAX && FLT64_EPSILON == DBL_EPSILON);
  return 0;
}
