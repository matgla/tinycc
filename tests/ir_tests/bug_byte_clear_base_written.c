/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* rmw_byte_clear fused `T = base + k` into the store although the base was
 * written in between, directly or through its address. */
#include <stdio.h>
__attribute__((noinline)) void thru(unsigned int *p, unsigned int *q)
{
  unsigned int **pp = &p;
  unsigned int *a = p + 1;
  unsigned int *b = 1 + p;
  *pp = q;
  *a &= ~0x0fu;
  *b &= ~0xf0u;
}
unsigned x[4] = {0x111111ffu, 0x222222ffu, 0x333333ffu, 0x444444ffu};
__attribute__((noinline)) void redef(unsigned *p, int k)
{
  unsigned *a = p + 1;
  p += k;
  unsigned *b = p + 1;
  *a &= ~0x0fu;
  *b &= ~0xf0u;
}
int main(void)
{
  unsigned int p[2] = {1, 0x123456ffu};
  unsigned int q[2] = {2, 0xabcdef99u};
  thru(p, q);
  printf("%08x %08x\n", p[1], q[1]);
  redef(x, 2);
  printf("%08x %08x %08x %08x\n", x[0], x[1], x[2], x[3]);
  return 0;
}
