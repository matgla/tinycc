/* Wide signed _BitInt(N), 64 < N and N % 32 != 0: widening to a wider
 * _BitInt must sign-extend the partial top limb, not leave the bits above
 * N % 32 zero (docs/bugs/bitint-wide-signed-widening-top-limb-not-sign-extended.md).
 * Includes the report's reproducer, more widths (65, 100, 127) and a
 * same-limb widening (70 -> 90), plus controls that must stay right:
 * positive and unsigned widening, limb-aligned 96, and narrowing.
 * Expected output: host gcc -std=c23.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

typedef _BitInt(128) s128;

static void ps(const char *n, s128 v)
{
  unsigned _BitInt(128) u = (unsigned _BitInt(128))v;
  printf("%s %016llx%016llx\n", n, (unsigned long long)(u >> 64), (unsigned long long)u);
}

int main(void)
{
  volatile int one = 1;
  _BitInt(70) a = -7wb * one;                      /* 70: top limb holds 6 bits */
  _BitInt(90) b = -0x567890abcdef1234567890wb * one;
  ps("w70", a);
  ps("w90", b);
  ps("lit", -0x1234567890abcdef1234567890wb);      /* a _BitInt(102) literal */
  s128 c = b;
  ps("div", c / 12345);
  ps("mod", c % 12345);
  ps("sar", c >> 33);
  printf("cmp %d %d\n", c < 0, a < (_BitInt(70))-6);
  printf("dbl %.6e\n", (double)c);

  /* more partial-top-limb widths */
  _BitInt(65) a65 = -3wb * one;
  _BitInt(100) a100 = -7wb * one;
  _BitInt(127) a127 = -5wb * one;
  ps("w65", a65);
  ps("w100", a100);
  ps("w127", a127);
  printf("dbl65 %.6e\n", (double)(s128)a65);
  printf("dbl127 %.6e\n", (double)(s128)a127);

  /* widening within one limb: 70 -> 90 */
  _BitInt(90) a90 = a;
  ps("w70to90", a90);

  /* controls: positive and unsigned widening, limb-aligned width */
  _BitInt(70) ap = 7wb * one;
  unsigned _BitInt(70) pu = 0x3fffffffffffffffffffffffffffuwb;
  _BitInt(96) a96 = -9wb * one;
  ps("pos70", ap);
  ps("u70", pu);
  ps("w96", a96);

  /* narrowing must keep masking to the destination width */
  _BitInt(70) narrow90 = b;
  _BitInt(90) narrow128 = c;
  ps("narrow90to70", narrow90);
  ps("narrow128to90", narrow128);
  return 0;
}
