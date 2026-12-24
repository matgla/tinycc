/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Assignments to a char/short parameter kept the untruncated value. */
#include <stdio.h>
__attribute__((noinline)) void f(unsigned short h, int n) { h = n; printf("%d\n", h); }
__attribute__((noinline)) void g(unsigned short h, int n) { h++; printf("%d\n", h); (void)n; }
__attribute__((noinline)) void k(signed char h, int n) { h += n; printf("%d\n", h); }
__attribute__((noinline)) int e(signed char h, int n) { int x = (h = n); return x + h * 1000; }
__attribute__((noinline)) void d(unsigned short h, int n) { h /= n; --h; printf("%d\n", h); }
__attribute__((noinline)) void b(_Bool h, int n) { h = n; printf("%d\n", h); }
int main(void)
{
  f(1, 70000);
  g(65535, 0);
  k(127, 1);
  printf("%d\n", e(1, 200));
  d(65535, -1);
  b(0, 256);
  return 0;
}
