/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:sccp took the sign-extended form of a word operand into a 64-bit OR. */
#include <stdio.h>
__attribute__((noinline)) int f(int k)
{
  int n = 0;
  for (unsigned long long i = 0xfffffff8ull; i < 0x100000008ull; i++)
    n += k;
  return n;
}
int main(void)
{
  printf("%d\n", f(1));
  return 0;
}
