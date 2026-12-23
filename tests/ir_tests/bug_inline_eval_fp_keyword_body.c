/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The speculative constant evaluator only knew `float` and `double`: a body
 * using _Float64 was folded with its FP helper calls suppressed. */
#include <stdio.h>
#ifndef __FLT64_MANT_DIG__
typedef float _Float32x_t;
#endif
static inline int f(int x)
{
  _Float64 y = x * 1.5;
  return (int)y;
}
static inline int g(int x)
{
  _Float32 y = (_Float32)x / 2;
  return (int)(y * 4);
}

int main(void)
{
  printf("%d %d\n", f(3), g(3));
  return 0;
}
