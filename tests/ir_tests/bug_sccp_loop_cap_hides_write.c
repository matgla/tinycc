/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Past the loop detector's cap, ssa:sccp took a loop for straight code. */
#include <stdio.h>
volatile int g;
#define W4 while (g); while (g); while (g); while (g);
#define W16 W4 W4 W4 W4
#define W64 W16 W16 W16 W16
__attribute__((noinline)) int f(int n, int k)
{
  int a[4], s = 0;
  a[0] = 5;
  a[1] = 1;
  a[2] = 2;
  a[3] = 3;
  W64 W64
  for (int i = 0; i < n; i++)
  {
    if (a[0] == 5)
      s += 1;
    else
      s += 100;
    a[0] = 7;
  }
  return s + a[k & 3];
}
int main(void)
{
  printf("%d\n", f(3, 1));
  return 0;
}
