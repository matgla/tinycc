/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The .rodata template of a large local array missed range copies and override clearing. */
#include <stdio.h>
#define X4 0x01010101, 0x01010101, 0x01010101, 0x01010101
__attribute__((noinline)) int f(void)
{
  int a[80] = {[0 ... 39] = 7, X4, X4, X4, X4, X4, X4};
  int s = 0;
  for (int i = 0; i < 40; i++)
    s += a[i];
  return s;
}
__attribute__((noinline)) int g(int i, int j)
{
  struct S { int v[4]; } a[20] = {[0] = {{1, 2, 3, 4}}, [0] = {{9}}, [1] = {{X4}}, [2] = {{X4}},
                                 [3] = {{X4}}, [4] = {{X4}}, [5] = {{X4}}, [6] = {{X4}}};
  return a[j].v[i];
}
int main(void)
{
  printf("%d\n", f());
  printf("%d %d %d %d\n", g(0, 0), g(1, 0), g(3, 0), g(3, 6));
  return 0;
}
