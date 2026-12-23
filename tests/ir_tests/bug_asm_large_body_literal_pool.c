/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A literal pool pending before an asm statement was placed after it, out of
 * reach of the narrow LDR when the body is large.  Fix: flush before the body. */
#include <stdio.h>

__attribute__((noinline)) unsigned f(unsigned a)
{
  unsigned s = a ^ 0x12345679u;
  __asm__ volatile("b 1f\n .space 1100\n1:");
  return s;
}

int main(void)
{
  printf("%08x\n", f(1));
  return 0;
}
