/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A long long bit-field of <= 32 bits in a union stayed long long. */
#include <stdio.h>
union U { unsigned long long x : 20; int i; };
union W { long long x : 40; int i; };
__attribute__((noinline)) int fu(union U *u) { return u->x - 21 < 0; }
int main(void)
{
  union U u;
  union W w;
  u.i = 0;
  u.x = 1;
  w.x = -5;
  printf("%d %u %u %u\n", fu(&u), (unsigned)sizeof(u.x - 21), (unsigned)sizeof(union U), (unsigned)sizeof(union W));
  printf("%lld\n", (long long)w.x);
  return 0;
}
