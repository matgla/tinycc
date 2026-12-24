/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:sccp folded `*p` to p's value. */
#include <stdio.h>
#define ADDR ((int *)0x20001000)
int **keep;
__attribute__((noinline)) int f(int *q)
{
  int *p;
  keep = &p;
  p = ADDR;
  int x = *p;
  return x == *(volatile int *)q;
}
int main(void)
{
  int *volatile a = ADDR;
  *a = 77;
  printf("%d\n", f(a));
  return 0;
}
