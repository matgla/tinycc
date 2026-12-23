/*
 *  TCC Tests - __builtin_isinff of a double constant
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* __builtin_isinff(x) converts x to float.  The runtime path did; the
 * constant fold (unary_builtin_fp) classified the argument in its own type,
 * so a finite double beyond float range (1e300, directly or through an inlined
 * parameter) was reported as not infinite. */
#include <stdio.h>

static inline __attribute__((always_inline)) int f(double x) { return __builtin_isinff(x) != 0; }
__attribute__((noinline)) int rt(double x) { return __builtin_isinff(x) != 0; }

int main(void)
{
  printf("%d %d\n", __builtin_isinff(1e300) != 0, rt(1e300));
  printf("%d %d\n", f(1e300), f(-1e300));
  printf("%d %d\n", f(1e39), rt(1e39));
  printf("%d %d\n", f(3e38), rt(3e38));
  printf("%d %d\n", f(1.0), rt(1.0));
  printf("%d %d\n", __builtin_isinff(1.0f / 0.0f), __builtin_isinf(1e300));
  return 0;
}
