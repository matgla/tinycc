/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:ptr_store_dse drops a store because it does not see a write to the root's own slot */
#include <stdio.h>
__attribute__((noinline)) void f(int *p, int *other) {
  int **pp = &p;
  *p = 1;
  *pp = other;
  *p = 2;
}
int main(void) {
  int a = 7, b = 8;
  f(&a, &b);
  printf("%d %d\n", a, b);
  return 0;
}
