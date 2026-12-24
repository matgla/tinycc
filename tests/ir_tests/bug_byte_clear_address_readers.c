/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* rmw_byte_clear deleted the address ADD although an MLA or a phi still read
 * it, and took a base that was itself a memory read. */
#include <stdio.h>
__attribute__((noinline)) unsigned mla(unsigned char *base, unsigned i, unsigned *out)
{
  unsigned char *a = base + 8;
  unsigned char *r;
  *(unsigned *)a &= 0xFFFFFF00u;
  r = a + i * 3u;
  *out = (unsigned)(r - base);
  return *out;
}
__attribute__((noinline)) unsigned phi(unsigned *base, int c, unsigned *other)
{
  unsigned *p;
  if (c)
  {
    p = base + 2;
    *p &= 0xFFFFFF00u;
  }
  else
    p = other;
  *p += 1;
  return *p ^ (unsigned)c;
}
__attribute__((noinline)) void load(unsigned **pp)
{
  unsigned *p = *pp + 2;
  *p &= 0xFFFFFF00u;
}
int main(void)
{
  unsigned w[8] = {0x111111ffu, 0x222222ffu, 0x333333ffu, 0x444444ffu};
  unsigned o = 41, out;
  unsigned *wp = w;
  printf("%u\n", mla((unsigned char *)w, 2, &out));
  printf("%08x\n", w[2]);
  w[2] = 0x333333ffu;
  unsigned r = phi(w, 1, &o);
  printf("%08x %08x\n", r, w[2]);
  r = phi(w, 0, &o);
  printf("%u %u\n", r, o);
  w[2] = 0x333333ffu;
  load(&wp);
  printf("%08x %d\n", w[2], wp == w);
  return 0;
}
