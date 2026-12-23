/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* asm: "Q" and "o" inputs were loaded into a register, so the template printed
 * the value where an address belongs.  Fix: they are memory operands. */
#include <stdio.h>

__attribute__((noinline)) int q(int *p)
{
  int v;
  __asm__("ldr %0, %1" : "=r"(v) : "Q"(*p));
  return v;
}

__attribute__((noinline)) int o(int *p)
{
  int v;
  __asm__("ldr %0, %1" : "=r"(v) : "o"(p[1]));
  return v;
}

__attribute__((noinline)) int m(int *p)
{
  int v;
  __asm__("ldr %0, %1" : "=r"(v) : "m"(p[1]));
  return v;
}

__attribute__((noinline)) void w(int *p, int v)
{
  __asm__("str %1, %0" : "=Q"(*p) : "r"(v));
}

int main(void)
{
  int a[2] = {11, 22};
  printf("%d %d %d", q(a), o(a), m(a));
  w(a, 33);
  printf(" %d\n", a[0]);
  return 0;
}
