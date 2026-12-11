/*
 * cg:or_flag: `x | (a != b)` -- the sticky bit soft float ORs into a shifted
 * mantissa -- is a conditional ORR under the compare's flags; the result is
 * the same for 32- and 64-bit x, in registers or spilled, for every condition.
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include <stdio.h>
typedef unsigned long long u64;

static volatile u64 v[8] = {0x123456789abcdef0ull, 0xfffffffffffffff8ull, 7, 0x8000000000000000ull, 0, 1, 0xff00, 3};
static volatile int vi[4] = {5, -3, 0, 64};

__attribute__((noinline)) u64 sticky_shift(u64 m, int n)
{
  if (n > 0 && n < 64)
    return (m >> n) | ((m << (64 - n)) != 0);
  return m;
}
__attribute__((noinline)) unsigned or_ne32(unsigned x, unsigned a, unsigned b) { return x | (a != b); }
__attribute__((noinline)) unsigned or_eq32(unsigned x, unsigned a, unsigned b) { return (a == b) | x; }
__attribute__((noinline)) u64 or_lt64(u64 x, int a, int b) { return x | (a < b); }
__attribute__((noinline)) u64 or_ugt64(u64 x, u64 a, u64 b) { return x | (a > b); }
/* enough live 64-bit values that the shifted mantissa is spilled across the test */
__attribute__((noinline)) u64 spilled(u64 a, u64 b, u64 c, u64 d, int n)
{
  u64 p = a * 3 + b, q = b * 5 + c, r = c * 7 + d, s = d * 11 + a, t = a ^ c;
  u64 m = (p >> n) | ((p << (64 - n)) != 0);
  return m + q + r + s + t + ((q ^ r) | (s != t));
}

int main(void)
{
  for (int k = 0; k < 8; k++)
    for (int j = 0; j < 4; j++)
      printf("%llx ", sticky_shift(v[k], vi[j]));
  printf("\n");
  printf("%x %x %x %x\n", or_ne32(8, 1, 2), or_ne32(8, 2, 2), or_eq32(8, 1, 2), or_eq32(8, 2, 2));
  printf("%llx %llx %llx %llx\n", or_lt64(v[0], vi[1], vi[0]), or_lt64(v[0], vi[0], vi[1]), or_ugt64(v[1], v[1], v[2]),
         or_ugt64(v[1], v[2], v[1]));
  printf("%llx %llx\n", spilled(v[0], v[1], v[2], v[3], 3), spilled(v[4], v[5], v[6], v[7], 13));
  return 0;
}
