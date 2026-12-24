/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* lhd_drop_repeated_guards drops a guard that an `asm goto` label enters */
#include <stdio.h>
__attribute__((noinline)) int f(int x, int y, int n)
{
  int r = 0;
  for (int i = 0; i < n; i++)
    r += i;
  if (y) {
    x = 0;
#ifdef __arm__
    __asm__ goto("b %l[mid]" : : : : mid);
#else
    goto mid;
#endif
  }
  if (x == 0)
    goto out;
mid:
  if (x == 0)
    goto out;
  r += 100;
out:
  return r;
}
int main(void)
{
  printf("%d\n", f(1, 1, 4));
  printf("%d\n", f(1, 0, 4));
  printf("%d\n", f(0, 0, 4));
  return 0;
}
