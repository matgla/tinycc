/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Complex + and - with a real operand and on long double:
 *  - the result type kept only VT_BTYPE, losing the long double flag of an ARM
 *    long double (double + VT_LONG): z + z was double _Complex;
 *  - a real operand was treated as x + 0.0i, so the imaginary part -0.0 of the
 *    other operand became +0.0 (Annex G keeps it, negated for real - complex);
 *  - an integer constant added to a float _Complex was rounded twice
 *    (through double). */
#include <stdio.h>

#define K(e) _Generic((e), long double _Complex: 1, double _Complex: 2, float _Complex: 3, default: 0)

__attribute__((noinline)) void kinds(long double _Complex z, long double x, double _Complex d)
{
  printf("%d %d %d %d\n", K(z + z), K(z - x), K(d + x), K(x + d));
}

__attribute__((noinline)) void zeros(double x, double _Complex z)
{
  double _Complex a = x + z, b = z + x, c = x - z, e = z - x;
  printf("%g %g | %g %g | %g %g | %g %g\n", __real__ a, __imag__ a, __real__ b, __imag__ b, __real__ c, __imag__ c,
         __real__ e, __imag__ e);
}

__attribute__((noinline)) void f(float _Complex z)
{
  float _Complex r = z + 0x20000020000001LL;
  printf("%.20g %g\n", (double)__real__ r, (double)__imag__ r);
}

int main(void)
{
  long double _Complex z = 1.0L;
  double _Complex d = 2.0;
  kinds(z, 1.0L, d);
  double _Complex nz = 1.0;
  __imag__ nz = -0.0;
  zeros(2.0, nz);
  __imag__ nz = 0.0;
  zeros(2.0, nz);
  {
    static const double _Complex cz = 1.0 - 0.0 * 1i;
    double _Complex k1 = 2.0 + (cz - 1.0 + 1.0), k2 = 2.0 - __builtin_complex(1.0, -0.0);
    printf("%g %g | %g %g\n", __real__ k1, __imag__ k1, __real__ k2, __imag__ k2);
  }
  f(0);
  return 0;
}
