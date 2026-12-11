/* _Float16 and __fp16 (IEEE binary16, 2 bytes): every stored value is rounded
 * to binary16 (nearest, ties to even), arithmetic is done in float.
 * Reference: arm-none-eabi-gcc -mfp16-format=ieee
 * (docs/bugs/half-float-storage-types.md).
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

static unsigned bits(_Float16 h) { unsigned short u; memcpy(&u, &h, 2); return u; }

_Float16 a = 1.0f16 / 3;          /* 0x3555 */
__fp16 b = 65504.0f;              /* largest finite: 0x7bff */
struct S { char c; _Float16 h; } s;

_Float16 add(_Float16 x, _Float16 y) { return x + y; }
_Float16 from_double(double d) { return d; }
_Float16 from_int(int i) { return i; }
int to_int(_Float16 h) { return h; }

int main(void)
{
  _Float16 x = 2049;              /* ties to even: 2048 */
  volatile float big = 70000.0f;  /* overflows to inf */
  _Float16 inf = big;
  _Float16 tiny = 0x1p-24f;       /* smallest subnormal */
  __fp16 c = b;
  printf("%u %u %u\n", (unsigned)sizeof a, (unsigned)sizeof s, (unsigned)_Alignof(_Float16));
  printf("%04x %04x %04x\n", bits(a), bits((_Float16)b), bits(x));
  printf("%04x %04x %04x\n", bits(inf), bits(tiny), bits(from_double(0.1)));
  printf("%04x %d %d\n", bits(add(a, a)), to_int(x), (int)(a * 3000));
  printf("%04x %d\n", bits(from_int(65520)), (int)c);
  return 0;
}
