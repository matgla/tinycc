/*
 * ra:and64_test_half and ra:tmp_into_var: 64-bit mask tests with a zero
 * word, and 64-bit variables updated in place, compute what the source says.
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include <stdio.h>

typedef unsigned long long u64;

__attribute__((noinline)) int bit52(u64 x) { return (x & (1ull << 52)) != 0; }
__attribute__((noinline)) int bit3(u64 x) { return (x & 8) == 0; }
__attribute__((noinline)) int himask(u64 x) { if (x & 0xF000000000000000ull) return 7; return 9; }
__attribute__((noinline)) u64 norm(u64 m, int *e)
{
  int k = 0;
  if (!m)
    return 0;
  while (m < (1ull << 55))
  {
    m <<= 1;
    k--;
  }
  while (m >= (1ull << 56))
  {
    m = (m >> 1) | (m & 1);
    k++;
  }
  *e = k;
  return m;
}

static const u64 xs[] = {0, 1, 8, 9, 0x10000000000000ull, 0x8000000000000000ull, 0xF000000000000001ull,
                         0x123456789ABCDEFull, 0xFFFFFFFFFFFFFFFFull, 0x00000000FFFFFFF7ull};

int main(void)
{
  unsigned h = 0;
  u64 acc = 0;
  for (unsigned k = 0; k < sizeof xs / sizeof xs[0]; k++)
  {
    int e = 0;
    h = h * 31 + (unsigned)(bit52(xs[k]) + 2 * bit3(xs[k]) + 4 * himask(xs[k]));
    acc = acc * 1000003u + norm(xs[k], &e) + (u64)(e + 100);
  }
  printf("mask %08x\n", h);
  printf("norm %016llx\n", acc);
  return 0;
}
