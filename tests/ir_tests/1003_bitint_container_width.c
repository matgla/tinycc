/* _BitInt(8) / _BitInt(16) arithmetic must wrap at 8 / 16 bits: the container
 * (byte / short) is wider than the type, but the arithmetic runs in a 32-bit
 * register and a bit-precise type is not promoted, so a result kept in a
 * register must be reduced to N bits, while a store into a variable truncates
 * it anyway (docs/bugs/bitint-container-width-result-not-truncated.md).  The
 * report's reproducer, plus the + * << and unary - / ~ shapes the report lists,
 * the signed wrap read through a cast, and the same patterns at widths 2, 31
 * and 32 that the fix must not change.  Expected output: host gcc -std=c23.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

static volatile unsigned _BitInt(8) a8 = 231uwb;
static volatile _BitInt(2) b2 = -2wb;
static volatile _BitInt(16) s16 = 30000wb;
static volatile unsigned _BitInt(16) u16 = 40000uwb;
static volatile unsigned _BitInt(8) m8 = 0xfduwb;
static volatile unsigned _BitInt(16) sh16 = 0x1234uwb;
static volatile _BitInt(8) n8 = -5wb;
static volatile unsigned _BitInt(31) u31 = 0x40000000uwb;
static volatile unsigned _BitInt(32) u32 = 0xfffffffduwb;

int main(void) {
    unsigned long long f = a8 + b2;      /* unsigned _BitInt(8): 231 + 254 */
    unsigned long long k = a8 + a8;      /* 462 mod 256 */
    long long m = s16 + s16;             /* signed: UB in C, but gcc wraps */
    unsigned long long u = u16 + u16;    /* unsigned _BitInt(16): 80000 mod 65536 */
    unsigned long long sh = sh16 << 8;   /* 0x123400 mod 65536 */
    unsigned long long p = m8 * m8;      /* 253*253 mod 256 */
    unsigned long long sw = (unsigned _BitInt(8))(n8 - 126wb); /* signed wrap, unsigned cast */
    unsigned long long neg = (unsigned)-a8;  /* unary -: 256 - 231 */
    unsigned long long notv = (unsigned)~a8; /* unary ~ */
    unsigned long long w31 = u31 + u31;  /* width 31: already reduced, must not change */
    unsigned long long w32 = u32 + u32;  /* width 32: the container is the register */
    printf("%llx %llx %lld %llx %llx %llx %llx %llx %llx %llx %llx\n",
           f, k, m, u, sh, p, sw, neg, notv, w31, w32);
    return 0;
}