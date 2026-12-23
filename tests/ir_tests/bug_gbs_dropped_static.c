/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A store shared onto a neighbour's base writes into a static that was dropped as unreferenced */
#include <stdio.h>
static long long X, Y, W;
__attribute__((noinline)) void f(long long a) { X = a; Y = a + 1; }
__attribute__((noinline)) long long g(void) { return X; }
__attribute__((noinline)) void set_w(long long v) { W = v; }
__attribute__((noinline)) long long get_w(void) { return W; }
int main(void)
{
  set_w(100);
  f(7);
  printf("%lld\n", g());
  printf("%lld\n", get_w());
  return 0;
}
