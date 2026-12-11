/*
 * A soft-float double stored to a union and read back as its integer bits,
 * and the other way round (sl_forward's 64-bit pun forward): the read is the
 * stored register pair.  Every result printed as bits.
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include <stdio.h>

typedef unsigned long long u64;
typedef union
{
  double d;
  u64 u;
} du;

__attribute__((noinline)) double neg(double a)
{
  du x, r;
  x.d = a;
  r.u = x.u ^ (1ull << 63);
  return r.d;
}

__attribute__((noinline)) double fabs_bits(double a)
{
  du x;
  x.d = a;
  x.u &= ~(1ull << 63);
  return x.d;
}

/* the bits flow through arithmetic and come back as a double */
__attribute__((noinline)) double next_up(double a)
{
  du x;
  x.d = a;
  if ((x.u << 1) == 0)
    x.u = 1;
  else if (x.u >> 63)
    x.u -= 1;
  else
    x.u += 1;
  return x.d;
}

/* two doubles taken apart and one rebuilt from both halves */
__attribute__((noinline)) double mix(double a, double b)
{
  du x, y, r;
  x.d = a;
  y.d = b;
  r.u = (x.u & 0xFFFFFFFF00000000ull) | (y.u & 0x00000000FFFFFFFFull);
  return r.d;
}

/* stored, overwritten, read: the second store wins */
__attribute__((noinline)) u64 last(double a, double b)
{
  du x;
  x.d = a;
  x.d = b;
  return x.u + 3;
}

static u64 bits(double d)
{
  du x;
  x.d = d;
  return x.u;
}

volatile double va = 3.25, vb = -0.0078125, vz = 0.0;

int main(void)
{
  double a = va, b = vb, z = vz;
  printf("neg %016llx %016llx\n", bits(neg(a)), bits(neg(b)));
  printf("fabs %016llx %016llx\n", bits(fabs_bits(a)), bits(fabs_bits(b)));
  printf("next_up %016llx %016llx %016llx\n", bits(next_up(a)), bits(next_up(b)), bits(next_up(z)));
  printf("mix %016llx\n", bits(mix(a, b)));
  printf("last %016llx\n", last(a, b));
  return 0;
}
