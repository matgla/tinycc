/*
 *  TCC Tests - a VLA as an arm of ?: decays to its base pointer
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* expr_cond decayed an array arm with gaddrof(), the address of the object.
 * A VLA's object sits behind its frame slot, which holds the base pointer:
 * the conditional yielded the slot's address (or a stack address) instead. */
#include <stdio.h>

__attribute__((noinline)) int f(int n, int c)
{
  int a[n];
  int b[n];
  a[0] = 10;
  b[0] = 20;
  int *p = c ? a : b;
  return p[0];
}

__attribute__((noinline)) int g(int n, int c)
{
  int a[n];
  int fixed[4] = {1, 2, 3, 4};
  a[1] = 7;
  int *p = c ? a : fixed;
  int *q = c ? fixed : a;
  return p[1] * 10 + q[1];
}

__attribute__((noinline)) int h(int n, int c)
{
  int a[n];
  a[0] = 5;
  return (c ? a : a)[0];
}

int main(void)
{
  printf("%d %d\n", f(3, 1), f(3, 0));
  printf("%d %d\n", g(3, 1), g(3, 0));
  printf("%d\n", h(2, 1));
  return 0;
}
