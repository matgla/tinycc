/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A 64-bit asm operand that is a value got one register: the prolog loaded its low word
 * only and the epilog stored one word, so the high half was the neighbour's. */
#include <stdio.h>

__attribute__((noinline)) long long one(long long v, long long w)
{
  long long o;
  __asm__ volatile("" : "=r"(o) : "0"(v), "r"(w));
  return o + 1;
}

__attribute__((noinline)) long long two(long long v, long long w)
{
  long long o1, o2;
  __asm__ volatile("" : "=r"(o1), "=r"(o2) : "0"(v), "1"(w));
  return o1 + o2;
}

__attribute__((noinline)) long long rw(long long v, long long w)
{
  __asm__ volatile("" : "+r"(v), "+r"(w));
  return v - w;
}

__attribute__((noinline)) long long const_match(long long v)
{
  long long r;
  __asm__ volatile("mov %0, %1" : "=&r"(r) : "0"(0x100000002LL));
  return r + v;
}

__attribute__((noinline)) long long const_match2(long long v)
{
  long long r, s;
  __asm__ volatile("" : "=r"(r), "=r"(s) : "0"(v), "1"(0x300000004LL));
  return r + s;
}

__attribute__((noinline)) long long spilled(long long a, long long b, long long c, long long d, long long e)
{
  long long x, y;
  __asm__ volatile("" : "=r"(x), "=r"(y) : "0"(e), "1"(d));
  return x * 3 + y + a + b + c;
}

long long glob;

__attribute__((noinline)) void to_memory(long long *p, long long v)
{
  long long t;
  __asm__ volatile("" : "=r"(t) : "0"(v));
  *p = t;
  __asm__ volatile("" : "=r"(glob) : "0"(t + 1));
}

int main(void)
{
  long long vals[4] = {1, 0x400000000LL + 2, 0x500000000LL, -0x600000000LL};
  long long m;
  int i;
  printf("%lld\n", one(0x100000005LL, 0x200000007LL));
  printf("%lld\n", two(0x100000005LL, 0x200000007LL));
  printf("%lld\n", rw(0x900000009LL, 0x200000007LL));
  for (i = 0; i < 4; i++)
    printf("%lld %lld\n", const_match(vals[i]), const_match2(vals[i]));
  printf("%lld\n", spilled(1, 2, 3, 0x700000001LL, 0x100000002LL));
  to_memory(&m, 0x1234567800000009LL);
  printf("%llx %llx\n", (unsigned long long)m, (unsigned long long)glob);
  return 0;
}
