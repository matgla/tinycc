/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A final -0.0f operand of || was taken for true by its bits. */
#include <stdio.h>
__attribute__((noinline)) int f1(int x) { return x || -0.0f; }
__attribute__((noinline)) int f2(int x, int y) { return x || y || -0.0; }
__attribute__((noinline)) int f3(int x) { int r = x || -0.0f; return r * 3; }
__attribute__((noinline)) int f4(int x) { return x && 0.5; }
int main(void)
{
  printf("%d %d\n", f1(0), f1(1));
  printf("%d %d\n", f2(0, 0), f2(0, 1));
  printf("%d %d\n", f3(0), f3(1));
  printf("%d %d\n", f4(0), f4(1));
  return 0;
}
