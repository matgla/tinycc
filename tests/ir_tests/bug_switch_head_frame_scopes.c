/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* switch_head moves the case bodies and leaves the blocks' frame scopes behind */
#include <stdio.h>
volatile int v;
__attribute__((noinline)) int *fill(int *p, int x) { for (int i = 0; i < 8; i++) p[i] = x; return p; }
__attribute__((noinline)) int sum(const int *p, const int *q) { int s = 0; for (int i = 0; i < 8; i++) s += p[i] + q[i]; return s; }
__attribute__((noinline)) int f(int x)
{
  int r = 0;
  switch (x) {
  case 1: {
    int a[8];
    int *p = fill(a, 1);
    v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++;
    v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++;
    int b[8];
    r = sum(p, fill(b, 100));
    break;
  }
  case 100: case 200: case 300: case 400: case 500: case 600: case 700: case 800: case 900:
  case 1000: case 1100: case 1200: case 1300: case 1400: case 1500: case 1600: r = 2;
  }
  return r;
}
int main(void) { printf("%d\n", f(1)); return 0; }
