/*
 *  TCC Tests - glibc's typedefs of the C23 _FloatN names
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* glibc's <bits/floatn-common.h> gives a compiler older than GCC 7 (tcc
 * defines no __GNUC__ on Linux) `typedef float _Float32;`, `typedef double
 * _Float64;` and `typedef double _Float32x;`.  Since _Float32/_Float64/_Float32x
 * are keywords (C23 Annex X) each read as `float float`: "too many basic types",
 * so x86_64-tcc could not include <stdio.h>.  A typedef that names a _FloatN
 * keyword after the very type the keyword denotes declares nothing now; the
 * types and their literals keep working. */
#include <stdio.h>

typedef float _Float32;
typedef double _Float64;
typedef double _Float32x;

_Float32 a = 1.5f32;
_Float64 b = 2.25f64;
_Float32x c = 3.0F32x;

static _Float32 half32(_Float32 x) { return x / 2; }

int main(void)
{
  typedef double _Float64; /* the same at block scope */
  _Float64 d = b * 2;
  printf("%d %d %d\n", (int)sizeof(_Float32), (int)sizeof(_Float64), (int)sizeof(_Float32x));
  printf("%.2f %.2f %.2f %.2f %.2f\n", (double)a, b, c, (double)half32(a), d);
  return 0;
}
