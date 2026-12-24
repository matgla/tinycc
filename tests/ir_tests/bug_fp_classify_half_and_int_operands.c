/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* isnan / isinf / signbit / islessgreater convert an operand that is not a
 * float or double first.  A _Float16 operand reached the helpers as its 16-bit
 * image, an integer one as its bit pattern (islessgreater(1.0f, 1) was true). */
#include <stdio.h>

#ifdef __TINYC__
typedef _Float16 H;
#else
typedef float H;
#endif

__attribute__((noinline)) int nn(H h) { return __builtin_isnan(h) != 0; }
__attribute__((noinline)) int ii(H h) { return __builtin_isinf(h) != 0; }
__attribute__((noinline)) int ss(H h) { return __builtin_signbit(h) != 0; }
__attribute__((noinline)) int lg(H a, H b) { return __builtin_islessgreater(a, b); }
__attribute__((noinline)) int lgf(float x, int n) { return __builtin_islessgreater(x, n); }
__attribute__((noinline)) int lgd(double x, int n) { return __builtin_islessgreater(x, n); }
__attribute__((noinline)) int lgi(int n, double x) { return __builtin_islessgreater(n, x); }

int main(void)
{
  volatile float z = 0.0f;
  H nanv = (H)(z / z), inf = (H)(1.0f / z), m = (H)-2.0f, p = (H)2.0f, one = (H)1.0f;
  printf("%d %d\n", nn(nanv), nn(p));
  printf("%d %d\n", ii(inf), ii(p));
  printf("%d %d\n", ss(m), ss(p));
  printf("%d %d %d\n", lg(one, p), lg(one, one), lg(nanv, one));
  printf("%d %d %d %d\n", lgf(1.0f, 1), lgf(1.0f, 2), lgd(1.0, 1), lgd(1.0, 2));
  printf("%d %d\n", lgi(2, 2.0), lgi(2, 3.0));
  return 0;
}
