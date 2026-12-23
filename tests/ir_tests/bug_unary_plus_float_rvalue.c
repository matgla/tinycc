/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Unary + on a floating operand left the lvalue on the stack, so `+a = 5` and
 * `&(+a)` compiled.  Fix: an unqualified rvalue, still without 0 + x. */
#include <stdio.h>

#if defined BAD_ASSIGN
void f(float a)
{
  +a = 5.0f;
}
#elif defined BAD_ADDRESS
void f(double a)
{
  double *p = &(+a);
  (void)p;
}
#elif defined OK
__attribute__((noinline)) float pf(const float a)
{
  __typeof__(+a) b = +a;
  b += 1.0f;
  return b;
}
__attribute__((noinline)) double pd(double *p)
{
  return +*p;
}
__attribute__((noinline)) double pz(double _Complex z)
{
  double _Complex w = +z;
  return __real__ w + __imag__ w;
}

int main(void)
{
  double m = -0.0;
  volatile float v = 2.5f;
  printf("%d %d %d %d\n", (int)pf(2.0f), __builtin_signbit(pd(&m)) != 0, (int)pz(__builtin_complex(3.0, 4.0)),
         (int)(+v * 2));
  return 0;
}
#endif
