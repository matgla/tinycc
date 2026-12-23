/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* An error during speculative constant evaluation of an asm operand freed the
 * asm statement's own string buffer. */
#include <stdio.h>
static inline int f(int x)
{
  return *(const int *)&x;
}
__attribute__((noinline)) int g(int a)
{
  int r = a;
  __asm__ volatile("" : "+r"(r) : "r"(f(1)));
  return r;
}
int main(void)
{
  printf("%d\n", g(42));
  return 0;
}
