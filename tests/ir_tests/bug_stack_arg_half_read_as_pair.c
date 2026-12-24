/*
 *  TCC IR regression test - a word of a 64-bit stack argument
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 *  This program is free software; you can redistribute it and/or modify it
 *  under the terms of the GNU Lesser General Public License, version 2 or later.
 */
/* mach_make_lo_half/hi_half left the word's type INT64, so its load was an
 * LDRD with a scratch for the other half; with no register free that was
 * `push {lr}; ldrd r3, lr, [sp, #off]` with OFF from before the push. */
#include <stdio.h>

__attribute__((noinline)) long long spilled(long long a, long long b, long long c, long long d, long long e)
{
  long long x, y;
  __asm__ volatile("" : "=r"(x), "=r"(y) : "0"(e), "1"(d));
  return x * 3 + y + a + b + c;
}

__attribute__((noinline)) long long pressed(long long a, long long b, long long c, long long d, long long e, long long f)
{
  long long x, y, z;
  __asm__ volatile("" : "=r"(x), "=r"(y), "=r"(z) : "0"(f), "1"(e), "2"(d));
  return x * 3 + y * 5 + z * 7 + c * 11 + a * 13 + b;
}

__attribute__((noinline)) long long one_word(long long a, long long b, long long c, long long d)
{
  return (a + c) ^ (b - d) ^ (c & d);
}

__attribute__((noinline)) double mixed(double a, long long b, double c, long long d)
{
  long long t;
  __asm__ volatile("" : "=r"(t) : "0"(d));
  return a + (double)(b ^ t) * c;
}

int main(void)
{
  printf("%lld\n", spilled(1, 2, 3, 0x700000001LL, 0x100000002LL));
  printf("%lld\n", pressed(1, 2, 0x300000003LL, 0x400000004LL, 0x500000005LL, 0x600000006LL));
  printf("%llx\n", (unsigned long long)one_word(0x1122334455667788LL, 0x100000000LL, 0x0102030405060708LL, 0x7F000000FFLL));
  printf("%lld\n", (long long)mixed(2.0, 5, 0.5, 0x100000001LL));
  return 0;
}
