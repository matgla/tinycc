/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:sccp deleted a constant phi that a store still named as its base. */
#include <stdio.h>
#include <stdint.h>
int g[8];
__attribute__((noinline)) void f(int c, int a, uintptr_t base)
{
  unsigned p;
  if (c)
    p = (a - a) + 8;
  else
    p = (a ^ a) + 8;
  *(int *)(p + base) = (int)p;
}
int main(void)
{
  f(1, 12, (uintptr_t)g);
  for (int i = 0; i < 8; i++)
    printf("%d\n", g[i]);
  return 0;
}
