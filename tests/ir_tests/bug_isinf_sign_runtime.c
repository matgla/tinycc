/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* __builtin_isinf_sign of a runtime operand was isinf(): -inf gave 1. */
#include <stdio.h>
__attribute__((noinline)) int is(double a) { return __builtin_isinf_sign(a); }
__attribute__((noinline)) int isf(float a) { return __builtin_isinf_sign(a); }
int reads;
volatile double vd;
int main(void)
{
  printf("%d %d %d\n", is(-__builtin_inf()), is(__builtin_inf()), is(1.0));
  printf("%d %d %d %d\n", isf(-__builtin_inff()), isf(__builtin_inff()), isf(-2.0f), is(__builtin_nan("")));
  double a[2] = {-__builtin_inf(), 0.0};
  double *p = a;
  int r = __builtin_isinf_sign(*p++);
  printf("%d %d\n", r, (int)(p - a));
  vd = -__builtin_inf();
  printf("%d\n", 10 + __builtin_isinf_sign(vd) * 3);
  return 0;
}
