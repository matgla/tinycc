/* C23 _BitInt(N) up to 64 bits: values wrap at N bits (unsigned), no integer
 * promotion, wb / uwb literals.  Layout reference: clang
 * --target=thumbv8m.main-none-eabi (docs/bugs/bitint-up-to-64.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

unsigned _BitInt(7) inc7(unsigned _BitInt(7) v) { return v + 1; }
unsigned _BitInt(33) add33(unsigned _BitInt(33) a, unsigned _BitInt(33) b) { return a + b; }
_BitInt(37) neg37(_BitInt(37) v) { return -v; }

int main(void)
{
  unsigned _BitInt(7) u = 127uwb;
  u = u + 1;                                  /* 0 */
  _BitInt(37) s = -5wb;
  unsigned _BitInt(40) m = 0xffffffffffuwb;
  m *= 3;                                     /* 0xfffffffffd */
  _BitInt(3) t = 1;
  t <<= 1;                                    /* 2 */
  printf("%u %lld %llx %d\n", (unsigned)u, (long long)s, (unsigned long long)m, (int)t);
  printf("%u %u %u %u\n", (unsigned)sizeof(_BitInt(7)), (unsigned)sizeof(_BitInt(37)),
         (unsigned)_Alignof(_BitInt(37)), (unsigned)sizeof(unsigned _BitInt(64)));
  printf("%u %llx %lld\n", (unsigned)inc7(127), (unsigned long long)add33(0x1ffffffffuwb, 2), (long long)neg37(12));
  unsigned _BitInt(64) w = 0xffffffffffffffffuwb;
  printf("%d %d\n", (int)(w + 1 == 0), _Generic(u + u, unsigned _BitInt(7): 1, default: 0));
  return 0;
}
