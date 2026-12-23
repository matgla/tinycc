/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* inline_param_copy deletes a conditional store and reads the source on paths that skip it */
#include <stdio.h>
static void two(unsigned *o, unsigned *p, unsigned a, int c) { if (c) *o = a; else *p = a + 100; }
__attribute__((noinline)) unsigned k(unsigned mask, int n)
{
  unsigned s = 1, v, x;
  for (int i = 0; i < n; i++) {
    int c = (mask >> i) & 1;
    two(&v, &x, i * 3 + 11, c);
    if (i > 2) s = s * 31 + v + x * 9;
  }
  return s;
}
int main(void)
{
  printf("%u\n", k(0x5b, 8));
  return 0;
}
