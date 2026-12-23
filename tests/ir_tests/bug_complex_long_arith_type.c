/*
 *  TCC Tests - arithmetic on _Complex long keeps the type
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* gen_complex_int_arith built its element and result types from the base type
 * alone; on a 32-bit target `long` is VT_INT | VT_LONG, so a + b, a - b,
 * a * b, a / b and a + c on _Complex long gave _Complex int (a different
 * type for _Generic, typeof and the like). */
#include <stdio.h>

#define KIND(x) _Generic((x), _Complex long: 1, _Complex int: 2, _Complex long long: 3, default: 0)

__attribute__((noinline)) int f(_Complex long a, _Complex long b, long c, _Complex int d)
{
  return KIND(a + b) * 100000 + KIND(a - b) * 10000 + KIND(a * b) * 1000 + KIND(a / b) * 100 + KIND(a + c) * 10 +
         KIND(d + d);
}

__attribute__((noinline)) long g(_Complex long a, _Complex long b)
{
  _Complex long s = a * b + a;
  return __real__ s * 1000 + __imag__ s;
}

int main(void)
{
  _Complex long a = 3, b = 2;
  __imag__ a = 1;
  __imag__ b = 4;
  printf("%d\n", f(a, b, 5, 7));
  printf("%ld\n", g(a, b));
  return 0;
}
