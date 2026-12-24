/*
 *  TCC Tests - folding (_Float16)double rounds once
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The constant fold of (_Float16)d went double -> float -> half
 * (half_const_as_float): a value just above a half-way point of the half grid
 * is an exact tie in float and rounded down.  The runtime helper
 * (__truncdfhf2) rounds the double once.  The fold must agree. */
#include <stdio.h>

__attribute__((noinline)) float rt(double d) { return (float)(_Float16)d; }

int main(void)
{
  float k = (float)(_Float16)(1.00048828125 + 0.000000000001);
  float r = rt(1.00048828125 + 0.000000000001);
  float tie = (float)(_Float16)1.00048828125;      /* an exact tie: to even (1.0) */
  float tie2 = (float)(_Float16)1.00146484375;     /* a tie to the upper even neighbour */
  float below = (float)(_Float16)(1.00048828125 - 0.000000000001);
  float big = (float)(_Float16)65519.9999999;      /* just below the overflow tie: 65504 */
  float huge = (float)(_Float16)65520.0;           /* the overflow tie: infinity */
  float sub = (float)(_Float16)5.960464477539063e-08; /* the smallest subnormal */
  printf("%.10f\n", (double)k);
  printf("%.10f\n", (double)r);
  printf("%.10f %.10f %.10f\n", (double)tie, (double)tie2, (double)below);
  printf("%g %g\n", (double)big, (double)huge);
  printf("%g\n", (double)sub);
  return 0;
}
