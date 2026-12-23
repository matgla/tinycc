/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `c ? x : (b = v)` wrote x into b when c was true. */
#include <stdio.h>
__attribute__((noinline)) int t(int c, int x, int y)
{
  int b = y;
  int r = c ? x : (b = 50);
  return r * 100 + b;
}
__attribute__((noinline)) double td(int c, double x)
{
  double b = 2;
  double r = c ? x : (b = 50);
  return r * 100 + b;
}
__attribute__((noinline)) long long tl(int c, long long x)
{
  long long b = 2;
  long long r = c ? x : (b = 50);
  return r * 100 + b;
}
__attribute__((noinline)) int tp(int c, int p)
{
  int r = c ? 7 : (p += 3);
  return r * 100 + p;
}
__attribute__((noinline)) float tc(int c, _Complex float x)
{
  _Complex float b = 2;
  _Complex float r = c ? x : (b = 50 + 1i);
  return __real__ r * 100 + __real__ b;
}
int main(void)
{
  printf("%d %d\n", t(1, 3, 4), t(0, 3, 4));
  printf("%g %g\n", td(1, 3), td(0, 3));
  printf("%lld %lld\n", tl(1, 3), tl(0, 3));
  printf("%d %d\n", tp(1, 2), tp(0, 2));
  printf("%g %g\n", (double)tc(1, 3 + 4i), (double)tc(0, 3 + 4i));
  return 0;
}
