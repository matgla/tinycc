/*
 *  TCC Tests - __attribute__((aligned(N))) on a variable length array
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The alignment given to VLA_ALLOC was the element type's only; the
 * variable's aligned(N), honoured for fixed-size locals, was never folded in. */
#include <stddef.h>
#include <stdio.h>

__attribute__((noinline)) unsigned f(int k)
{
  long long big[k + 1] __attribute__((aligned(16)));
  big[k] = k;
  return (unsigned)(size_t)big & 15;
}

__attribute__((noinline)) unsigned g(int k)
{
  char c[k + 1];
  long long big[k + 1] __attribute__((aligned(32)));
  c[0] = 1;
  return ((unsigned)(size_t)big & 31) + c[0];
}

__attribute__((noinline)) int h(int k)
{
  char c[k + 3];
  struct S
  {
    int n;
    char tail[k];
  } s __attribute__((aligned(64)));
  c[0] = 1;
  s.n = 2;
  return (int)(((size_t)&s & 63) + c[0] + s.n);
}

int main(void)
{
  for (int k = 1; k < 9; k++)
    printf("%u %u\n", f(k), g(k));
  printf("%d %d\n", h(1), h(6));
  return 0;
}
