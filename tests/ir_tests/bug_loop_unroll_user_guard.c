/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_unroll took any `CMP iv; JUMPIF` ahead of the loop for its dead
 * zero-trip guard and deleted it, together with the IV's init. */
#include <stdio.h>
#define NI __attribute__((noinline))
NI int f(int k, int *a) {
  int i = 0;
  int r = 1;
  if (i < k)
    goto out;
  for (; i < 4; i++)
    a[i] = 10 + i;
  r = 2;
out:
  return r;
}
int main(void) {
  int a[4] = {0, 0, 0, 0};
  printf("%d ", f(5, a));
  printf("%d\n", a[0]);
  printf("%d ", f(-5, a));
  printf("%d\n", a[0]);
  return 0;
}
