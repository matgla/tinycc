/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Rounding a float/double to binary16 that carries out of the mantissa bumps
 * the exponent; it is infinity only from the largest exponent.  The runtime
 * returned infinity for every value just below a power of two. */
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) unsigned f2h(float f)
{
  _Float16 h = (_Float16)f;
  unsigned short u;
  memcpy(&u, &h, 2);
  return u;
}
__attribute__((noinline)) unsigned d2h(double f)
{
  _Float16 h = (_Float16)f;
  unsigned short u;
  memcpy(&u, &h, 2);
  return u;
}

int main(void)
{
  printf("%04x\n", f2h(0.99999f));
  printf("%04x\n", d2h(0.99999));
  printf("%04x\n", f2h(1.99999f));
  printf("%04x\n", d2h(-3.99999));
  printf("%04x\n", f2h(65519.0f));
  printf("%04x\n", f2h(65520.0f));
  printf("%04x\n", d2h(65520.0));
  return 0;
}
