/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:ptr_store_dse drops a store that an indexed store with a memory index may cover */
#include <stdio.h>
__attribute__((noinline)) void f(int *p, int *q, int *r) {
  p[0] = 1;
  q[*r] = 99;
  p[0] = 2;
}
int main(void) {
  int a[4] = {0, 0, 0, 0};
  int b[4] = {10, 20, 30, 40};
  f(a, b, a);
  printf("%d %d %d\n", a[0], b[0], b[1]);
  return 0;
}
