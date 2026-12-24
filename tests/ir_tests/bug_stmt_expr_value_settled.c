/*
 *  TCC Tests - a statement expression's value is read where its braces end
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The last expression of ({ ... }) was left on the value stack as an lvalue.
 * prev_scope ran the block's cleanups first, so `x` was read after the
 * cleanup had written -1 into it; and in `({ g++; g; }) + h()` g was read
 * after h() ran. */
#include <stdio.h>

static void clr(int *p) { *p = -1; }
int g;

__attribute__((noinline)) int f(int v)
{
  int r = ({ int x __attribute__((cleanup(clr))) = v; x; });
  return r;
}
__attribute__((noinline)) int h(void)
{
  g = 100;
  return 0;
}
__attribute__((noinline)) int k(void) { return ({ g++; g; }) + h(); }
__attribute__((noinline)) int m(void)
{
  g = 5;
  return ({ g++; g; }) == ({ g--; g; });
}
__attribute__((noinline)) int n(int v)
{
  return ({ int y __attribute__((cleanup(clr))) = v; y; }) + ({ int z = 1; z; });
}

int main(void)
{
  g = 0;
  printf("%d\n", f(3));
  printf("%d\n", k());
  printf("%d\n", m());
  printf("%d\n", n(7));
  return 0;
}
