/* __bf16: the top 16 bits of a float (8-bit precision), 2 bytes; stores
 * round to nearest even (docs/bugs/bf16-type.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>
#include <string.h>

static unsigned bits(__bf16 h) { unsigned short u; memcpy(&u, &h, 2); return u; }

__bf16 a = 1.0bf16 / 3;           /* 0x3eab */
__bf16 mul(__bf16 x, __bf16 y) { return x * y; }

int main(void)
{
  __bf16 x = 257.0f;              /* ties to even: 256 */
  __bf16 y = 0.1;                 /* from double: 0x3dcd */
  volatile float qnan = __builtin_nanf("");
  __bf16 n = qnan;
  printf("%u %04x %04x %04x\n", (unsigned)sizeof a, bits(a), bits(x), bits(y));
  printf("%d %d %d\n", (bits(n) & 0x7fc0) == 0x7fc0, (int)mul(x, (__bf16)3.0f), (int)(a * 3000));
  return 0;
}
