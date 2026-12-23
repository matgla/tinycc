/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A frame slot a nested function writes through the static chain left the loop. */
#include <stdio.h>
__attribute__((noinline)) int f(int n, int k)
{
  int a[2];
  int s = 0;
  a[0] = k;
  __attribute__((noinline)) void g(void) { a[0] += 3; }
  do
  {
    g();
    s += (a[0] * 7) ^ n;
  } while (--n > 0);
  return s;
}
__attribute__((noinline)) int h(int n, int k)
{
  int a[2];
  a[0] = k;
  __attribute__((noinline)) int in(int m)
  {
    int s = 0;
    do
    {
      a[1] = m;
      s += a[0] * 7;
      a[0]++;
    } while (--m > 0);
    return s;
  }
  return in(n);
}
int main(void)
{
  printf("%d\n", f(4, 5));
  printf("%d\n", h(4, 5));
  return 0;
}
