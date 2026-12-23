/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:sccp took `*p = k` for a write of p, `*p` for a read of p, and a
 * constant phi's address use for its value. */
#include <stdio.h>
int obj = 77;
int **keep;
__attribute__((noinline)) int f(int *q, int c)
{
  int *p;
  keep = &p;
  *(p = q) = 0;
  if (p == 0)
    return 1;
  return c;
}
#define P ((unsigned *)0x20001000)
__attribute__((noinline)) unsigned g(int x)
{
  unsigned *a = P;
  if (x == 3)
  {
    if (x != 3)
      a = P + 1;
  }
  return *a;
}
int main(void)
{
  int r = f(&obj, 5);
  printf("%d %d\n", r, obj);
  P[0] = 7;
  P[1] = 8;
  printf("%u\n", g(3));
  return 0;
}
