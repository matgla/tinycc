/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* licm_global_load took the store through st[i].p for a store into st. */
#include <stdio.h>
int g = 1;
struct S { int *p; int x, y; } st[4];
__attribute__((noinline)) int f(int n, int k)
{
  int s = 0;
  for (int i = 0; i < n; i++)
  {
    s += g;
    st[i & 3].p[k] = i + 10;
  }
  return s;
}
int main(void)
{
  for (int i = 0; i < 4; i++)
    st[i].p = &g;
  int r = f(5, 0);
  printf("%d %d\n", r, g);
  return 0;
}
