/* Converting a value INTO a bit-precise integer must reduce it to N bits
 * (C23 6.3.1.3) even when the source and the target share the container: the
 * conversion is not a no-op there.  The shapes are the reviewer's reproducer of
 * docs/bugs/bitint-up-to-64.md plus the same conversion by assignment, store
 * into a volatile, array element, parameter and return, and the signedness
 * change at the same width.  Expected output: host gcc -std=c23.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

static volatile _BitInt(7) s7 = 49wb;
static volatile _BitInt(7) n7 = -5wb;
static volatile _BitInt(15) s15 = -16000wb;
static volatile _BitInt(48) s48 = 0x7fff12345678wb;
static volatile unsigned _BitInt(31) u31 = 0x7fffabcduwb;
static volatile unsigned _BitInt(16) u16 = 0xabcd;
static volatile int i31 = 0x7fffffff;
static volatile unsigned int ui32 = 0xffffffffu;
static volatile int ineg = -5;
static volatile unsigned int uhigh = 0x80000000u;
static volatile long long ll = 0x9ec5240b7b59ce48LL;
static volatile unsigned long long ull = 0xfedcba9876543210ull;
static volatile signed char sch = 100;
static volatile signed short ssh = 30000;
static volatile signed char schn = -5;
static volatile unsigned int uhi = 0x80000001u;

static _BitInt(2) id2(_BitInt(2) x) { return x; }
static _BitInt(40) id40(_BitInt(40) x) { return x; }
static unsigned _BitInt(48) idu48(unsigned _BitInt(48) x) { return x; }

int main(void)
{
  /* bit-precise -> narrower bit-precise, the same container */
  _BitInt(2) a = s7;
  _BitInt(6) b = s7;
  unsigned _BitInt(1) c = s7;
  _BitInt(14) d = s15;
  _BitInt(40) e = s48;
  unsigned _BitInt(15) f = s15;
  unsigned _BitInt(7) g = n7;
  unsigned _BitInt(16) h = n7;
  /* same width, the signedness changes */
  _BitInt(15) i = u16;
  _BitInt(7) j = n7;
  /* the container changes: these were already right */
  unsigned _BitInt(16) k = u31;
  _BitInt(5) l = i31;
  unsigned _BitInt(20) m = ull;

  /* standard integer -> bit-precise, the same container */
  _BitInt(31) n = i31;
  _BitInt(31) o = ui32;
  _BitInt(48) p = ll;
  unsigned _BitInt(40) q = ull;
  _BitInt(7) r = sch;
  _BitInt(16) s = ssh;
  /* a type that fills its container: the bits are the container's */
  unsigned _BitInt(32) t = ineg;
  _BitInt(32) u = uhigh;
  _BitInt(64) v = ll;
  unsigned _BitInt(64) w = ull;

  /* a bit-precise value widened into a container of another signedness */
  unsigned _BitInt(8) z1 = schn;
  unsigned _BitInt(16) z2 = schn;
  unsigned _BitInt(8) z3 = n7;
  /* the same size, the signedness changes: not the sbt == dbt shortcut */
  unsigned _BitInt(31) z4 = ineg;
  _BitInt(31) z5 = uhi;
  unsigned _BitInt(7) z6 = u16;

  printf("narrow %lld %lld %lld %lld %llx %u %lld %lld\n", (long long)a, (long long)b, (long long)c,
         (long long)d, (unsigned long long)e, (unsigned)f, (long long)g, (long long)h);
  printf("same-width %lld %lld\n", (long long)i, (long long)j);
  printf("container %llx %lld %llx\n", (unsigned long long)k, (long long)l, (unsigned long long)m);
  printf("std %lld %lld %llx %llx %lld %lld\n", (long long)n, (long long)o, (unsigned long long)p,
         (unsigned long long)q, (long long)r, (long long)s);
  printf("filling %u %lld %lld %llx\n", (unsigned)t, (long long)u, (long long)v, (unsigned long long)w);
  printf("widen-sign %u %u %u %u %lld %u\n", (unsigned)z1, (unsigned)z2, (unsigned)z3, (unsigned)z4,
         (long long)z5, (unsigned)z6);

  /* the explicit cast, same container */
  printf("cast %lld %llx %llx\n", (long long)(_BitInt(2))s7, (unsigned long long)((_BitInt(40))s48),
         (unsigned long long)((unsigned _BitInt(40))ull));

  /* assignment to a bit-precise object */
  {
    _BitInt(2) x = 0;
    _BitInt(40) y = 0;
    unsigned _BitInt(48) z = 0;
    x = s7;
    y = s48;
    z = ull;
    printf("assign %lld %llx %llx\n", (long long)x, (unsigned long long)y, (unsigned long long)z);
  }

  /* store into a volatile and into an array element */
  {
    volatile _BitInt(48) vv = 0;
    static _BitInt(7) arr[2];
    vv = ll;
    arr[0] = s7;
    arr[1] = sch;
    printf("store %llx %lld %lld\n", (unsigned long long)vv, (long long)arr[0], (long long)arr[1]);
  }

  /* a parameter and a return value */
  printf("call %lld %llx %llx\n", (long long)id2(s7), (unsigned long long)id40(s48),
         (unsigned long long)idu48(ull));

  /* the value is still reduced after such a conversion, and the conversion of a
     value that already fits is not changed */
  {
    _BitInt(2) x = s7;
    _BitInt(9) y = s7;
    printf("after %lld %lld %lld\n", (long long)(x + 1), (long long)(x * 3), (long long)y);
  }
  {
    unsigned _BitInt(8) p8 = schn;
    unsigned _BitInt(16) p16 = n7;
    printf("after-widen %u %u\n", (unsigned)(p8 + 1), (unsigned)(p16 * 2));
  }
  return 0;
}
