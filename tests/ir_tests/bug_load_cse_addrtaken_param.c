/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:load_cse keeps a load through a parameter over a store that changes the parameter through its address */
#include <stdio.h>
__attribute__((noinline)) int m(int *p) {
  int s = *p;
  int **q = &p; *q = p + 3;
  return s * 100 + *p;
}
int main(void) {
  int a[40];
  for (int i = 0; i < 40; i++) a[i] = i + 1;
  printf("%d\n", m(a));
  return 0;
}
