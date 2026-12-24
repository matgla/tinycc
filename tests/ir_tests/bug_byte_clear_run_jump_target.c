/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* rmw_byte_clear merged clears across a label: the jumping path cleared more. */
#include <stdio.h>
__attribute__((noinline)) unsigned f(unsigned *p, int c)
{
  if (c)
    goto L;
  *p &= 0xFFFFFFF0u;
L:
  *p &= 0xFFFFFF0Fu;
  return *p;
}
int main(void)
{
  unsigned a = 0x123456ffu, b = 0x123456ffu;
  printf("%08x\n", f(&a, 1));
  printf("%08x\n", f(&b, 0));
  return 0;
}
