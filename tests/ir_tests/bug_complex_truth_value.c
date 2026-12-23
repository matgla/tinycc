/*
 *  TCC Tests - a _Complex value as a condition or converted to _Bool
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A complex value is false only when both parts are zero.  `if (z)`,
 * `z ? :`, `z && x`, loop conditions (tcc_ir_codegen_test_gen) and
 * `(_Bool)z` (gen_cast_complex_runtime) tested the real part only (the
 * first word of it), so 0 + 1i was false. */
#include <stdio.h>

__attribute__((noinline)) int c_if(double re, double im)
{
  double _Complex z = __builtin_complex(re, im);
  if (z)
    return 1;
  return 0;
}
__attribute__((noinline)) int c_tern(double re, double im)
{
  double _Complex z = __builtin_complex(re, im);
  return z ? 1 : 0;
}
__attribute__((noinline)) int c_and(double re, double im, int x)
{
  double _Complex z = __builtin_complex(re, im);
  return z && x;
}
__attribute__((noinline)) int c_while(double re, double im)
{
  double _Complex z = __builtin_complex(re, im);
  int n = 0;
  while (z)
  {
    n++;
    z = 0;
  }
  return n;
}
__attribute__((noinline)) int c_bool(double re, double im)
{
  double _Complex z = __builtin_complex(re, im);
  return (_Bool)z;
}
__attribute__((noinline)) int c_not(double re, double im)
{
  double _Complex z = __builtin_complex(re, im);
  return !z;
}
__attribute__((noinline)) int cf_if(float re, float im)
{
  float _Complex z = __builtin_complex(re, im);
  if (z)
    return 1;
  return 0;
}
__attribute__((noinline)) int cf_bool(float re, float im)
{
  float _Complex z = __builtin_complex(re, im);
  return (_Bool)z;
}
__attribute__((noinline)) int ci_if(long long re, long long im)
{
  _Complex long long z;
  __real__ z = re;
  __imag__ z = im;
  if (z)
    return 1;
  return 0;
}
__attribute__((noinline)) int konst(int x)
{
  int r = 0;
  if (__builtin_complex(0.0, 1.0))
    r |= 1;
  if (__builtin_complex(0.0, 0.0))
    r |= 2;
  if (__builtin_complex(1.0, 0.0))
    r |= 4;
  r |= (__builtin_complex(0.0, 1.0) ? 8 : 0);
  r |= (__builtin_complex(0.0f, 0.0f) ? 16 : 0);
  r |= (_Bool)__builtin_complex(0.0, 1.0) ? 32 : 0;
  r |= (_Bool)__builtin_complex(0.0, 0.0) ? 64 : 0;
  return r + x;
}

int main(void)
{
  printf("%d %d %d %d %d\n", c_if(0, 1), c_if(1, 0), c_if(0, 0), c_if(-0.0, 0), c_if(-0.0, 0.5));
  printf("%d %d %d\n", c_tern(0, 1), c_tern(1, 0), c_tern(0, 0));
  printf("%d %d %d\n", c_and(0, 1, 1), c_and(0, 1, 0), c_and(0, 0, 1));
  printf("%d %d %d\n", c_while(0, 1), c_while(2, 0), c_while(0, 0));
  printf("%d %d %d\n", c_bool(0, 1), c_bool(3, 0), c_bool(0, 0));
  printf("%d %d %d\n", c_not(0, 1), c_not(3, 0), c_not(0, 0));
  printf("%d %d %d\n", cf_if(0, 1), cf_if(1, 0), cf_if(0, 0));
  printf("%d %d %d\n", cf_bool(0, 1), cf_bool(1, 0), cf_bool(0, 0));
  printf("%d %d %d\n", ci_if(0, 1), ci_if(1, 0), ci_if(0, 0));
  printf("%d\n", konst(0));
  return 0;
}
