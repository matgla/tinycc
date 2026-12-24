/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A vector cast of a scalar living in a register used its value as an address. */
#include <stdio.h>
typedef int v2si __attribute__((vector_size(8)));
__attribute__((noinline)) v2si k2(long long x) { return (v2si)x; }
__attribute__((noinline)) int k3(long long x)
{
  long long y = x + 1;
  v2si r = (v2si)y;
  return r[0] * 10 + r[1];
}
long long g = 0x0000000200000001LL;
__attribute__((noinline)) int k4(long long *p)
{
  v2si a = (v2si)g;
  v2si b = (v2si)*p;
  return a[1] * 100 + b[1];
}
int main(void)
{
  v2si r = k2(0x0000000700000003LL);
  long long v = 0x0000000900000000LL;
  printf("%d %d\n", r[0], r[1]);
  printf("%d %d\n", k3(0x0000000700000003LL), k4(&v));
  return 0;
}
