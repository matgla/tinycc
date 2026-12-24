/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* __imag__ of an 8-byte complex rvalue shifted a 32-bit int by 32. */
#include <stdio.h>
__attribute__((noinline)) void u(_Complex float p, _Complex float r, int k)
{
  float i = __imag__(k ? p : r);
  float re = __real__(k ? p : r);
  printf("%g %g\n", (double)i, (double)re);
}
__attribute__((noinline)) void v(_Complex int p, _Complex int r, int k)
{
  printf("%d %d\n", __imag__(k ? p : r), __real__(k ? p : r));
}
int main(void)
{
  u(5 + 6i, 1 + 2i, 1);
  u(5 + 6i, 1 + 2i, 0);
  v(5 - 6i, 1 + 2i, 1);
  v(5 + 6i, -1 - 2i, 0);
  return 0;
}
