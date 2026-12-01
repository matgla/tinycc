/*
 *  TCC Tests - _Complex members of packed structs at unaligned offsets
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A packed _Complex member was read and written as one LDRD/STRD pair, which
 * faults on an unaligned address.  Packed complex halves now use single
 * word accesses; aligned complex members and packed scalars are unchanged. */
#include <complex.h>
#include <stdio.h>

typedef struct __attribute__((packed)) {
  char c;
  _Complex float z;
} PK;

typedef struct __attribute__((packed)) {
  char c[3];
  _Complex double d;
  long long ll;
} PKD;

typedef struct {
  char c;
  _Complex float z;
} AL;

__attribute__((noinline)) float im(_Complex float c) { return cimagf(c); }
__attribute__((noinline)) float re(_Complex float c) { return crealf(c); }
__attribute__((noinline)) double imd(_Complex double c) { return cimag(c); }
__attribute__((noinline)) _Complex float id(_Complex float c) { return c; }
__attribute__((noinline)) float viapk(PK *p) { return im(p->z); }
__attribute__((noinline)) float viapk_re(PK *p) { return re(p->z); }
__attribute__((noinline)) void setpk(PK *p, _Complex float v) { p->z = v; }
__attribute__((noinline)) _Complex float getpk(PK *p) { return p->z; }
__attribute__((noinline)) double viapkd(PKD *p) { return imd(p->d); }
__attribute__((noinline)) void setpkd(PKD *p, _Complex double v) { p->d = v; }
__attribute__((noinline)) void copypk(PK *dst, PK *src) { dst->z = src->z; }
__attribute__((noinline)) float viaal(AL *p) { return im(p->z); }

int main(void)
{
  PK pk, pk2;
  PKD pkd;
  AL al;

  pk.c = 1;
  pk.z = id(4.0f + 5.5f * I);
  printf("%d %d\n", (int)(viapk(&pk) * 10), (int)(im(pk.z) * 10));
  printf("%d\n", (int)(viapk_re(&pk) * 10));
  setpk(&pk, id(1.25f + 2.5f * I));
  printf("%d %d %d\n", (int)(re(getpk(&pk)) * 100),
         (int)(im(getpk(&pk)) * 100), pk.c);
  pk2.c = 7;
  copypk(&pk2, &pk);
  printf("%d %d %d\n", (int)(re(pk2.z) * 100), (int)(im(pk2.z) * 100), pk2.c);

  pkd.c[0] = 9;
  pkd.ll = 0x123456789abcdefLL;
  setpkd(&pkd, 3.0 + 7.75 * I);
  printf("%d %d %llx\n", (int)(viapkd(&pkd) * 100), pkd.c[0],
         (unsigned long long)pkd.ll);

  al.c = 2;
  al.z = id(6.0f + 8.5f * I);
  printf("%d %d\n", (int)(viaal(&al) * 10), al.c);
  return 0;
}
