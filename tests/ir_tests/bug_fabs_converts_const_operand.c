/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* fabs/fabsf of a constant kept the operand's FP type: convert to the parameter type first. */
#include <stdio.h>
static inline __attribute__((always_inline)) double fa(double d) { return __builtin_fabsf(d); }
static inline __attribute__((always_inline)) int sz(double d) { return sizeof(__builtin_fabsf(d)) + __builtin_isfinite(d); }
static inline __attribute__((always_inline)) int f4(float x) { return sizeof(__builtin_fabs(x)); }
int main(void)
{
  volatile double v = -0.1;
  printf("%.17g %.17g\n", fa(-0.1), fa(v));
  printf("%d %d\n", sz(0.1), f4(0.1f));
  printf("%d %.17g\n", (int)sizeof(__builtin_fabs(1.0f)), (double)__builtin_fabsf(-0.1));
  printf("%.17g %.17g\n", __builtin_fabs(-2.5), (double)__builtin_fabsl(-1.5f));
  return 0;
}
