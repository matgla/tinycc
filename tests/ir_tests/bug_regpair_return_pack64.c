/*
 *  TCC IR - 8-byte struct return: halves computed in r0/r1, 32-bit product
 *  of a widening multiply (ssa narrow_mull_lo + ra PACK64 return hint)
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include <stdio.h>

typedef unsigned long long u64;
typedef long long s64;

struct ts
{
  int sec;
  int nsec;
};

struct pair
{
  unsigned lo;
  unsigned hi;
};

volatile u64 clock_us = 3250000ull;

__attribute__((noinline)) u64 realtime_us(void)
{
  return clock_us;
}

/* the kernel's now_timespec: nsec is the low word of a 64-bit multiply */
__attribute__((noinline)) static struct ts now_ts(void)
{
  u64 now = realtime_us();
  struct ts r = {(int)(now / 1000000), (int)((now % 1000000) * 1000)};
  return r;
}

__attribute__((noinline)) unsigned umull_lo(unsigned a, unsigned b)
{
  return (unsigned)((u64)a * b);
}

__attribute__((noinline)) int smull_lo(int a, int b)
{
  return (int)((s64)a * b);
}

/* the high word is still read: stays a widening multiply */
__attribute__((noinline)) unsigned umull_hi(unsigned a, unsigned b)
{
  return (unsigned)(((u64)a * b) >> 32);
}

__attribute__((noinline)) static struct pair pack(unsigned a, unsigned b)
{
  struct pair p = {a * 3u + 1u, b * 5u + 2u};
  return p;
}

__attribute__((noinline)) static struct pair pack_swapped(unsigned a, unsigned b)
{
  struct pair p = {b - a, a ^ b};
  return p;
}

int main(void)
{
  struct ts t = now_ts();
  printf("ts %d %d\n", t.sec, t.nsec);
  clock_us = 4294967295000123ull;
  t = now_ts();
  printf("ts %d %d\n", t.sec, t.nsec);
  printf("umull_lo %u %u\n", umull_lo(0x10001u, 0x10001u), umull_lo(0xffffffffu, 0xffffffffu));
  printf("smull_lo %d %d\n", smull_lo(-3, 7), smull_lo(0x7fffffff, -2));
  printf("umull_hi %u %u\n", umull_hi(0x10001u, 0x10001u), umull_hi(0xffffffffu, 0xffffffffu));
  struct pair p = pack(10u, 20u);
  printf("pack %u %u\n", p.lo, p.hi);
  p = pack_swapped(3u, 10u);
  printf("pack_swapped %u %u\n", p.lo, p.hi);
  return 0;
}
