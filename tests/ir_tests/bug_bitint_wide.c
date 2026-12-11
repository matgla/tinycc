/* C23 _BitInt(N) wider than 64 bits (docs/bugs/bitint-wider-than-64.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

unsigned _BitInt(128) sq(unsigned _BitInt(128) v) { return v * v; }

int main(void)
{
  unsigned _BitInt(128) a = sq(0xffffffffffffffffuwb);   /* 0xfffffffffffffffe0000000000000001 */
  _BitInt(100) b = -1wb;
  b >>= 3;                                                /* still -1 */
  unsigned _BitInt(65) c = 0x10000000000000000uwb + 5;    /* bit 64 set */
  printf("%llx %llx\n", (unsigned long long)(a >> 64), (unsigned long long)a);
  printf("%lld %llu %u\n", (long long)b, (unsigned long long)(c >> 1), (unsigned)(c / 3 % 1000));
  printf("%u\n", (unsigned)sizeof(unsigned _BitInt(128)));
  return 0;
}
