/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Late re-optimization replays a function without its VLA parameter bound: the row size slot is never written */
#include <stdio.h>
static int bound = 3;
__attribute__((noinline)) static int f(int n, int a[n][bound]) { int s = sizeof(a[0]) / sizeof(int); return a[1][0] + s; }
int main(void)
{
  int a[2][3] = {{1, 2, 3}, {4, 5, 6}};
  printf("%d\n", f(2, a));
  return 0;
}
