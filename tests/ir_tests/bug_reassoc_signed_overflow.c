/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* reassoc merges two signed offsets into a wrapped constant that later folds trust */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fno-vrp")
#endif
#include <limits.h>
__attribute__((noinline)) int h(int *p)
{
  int x = *p;
  int y = (x + INT_MAX) + 2;
  return y > x;
}
int main(void)
{
  int v = -10;
  printf("%d\n", h(&v));
  return 0;
}
