/*
 *  TCC Tests - va_arg of a packed struct uses the caller's alignment
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The caller and a named callee place a struct argument at the smaller of its
 * AAPCS natural alignment and its declared alignment; va_arg used the natural
 * one alone, so a struct of a long long under #pragma pack(4) was read from
 * the 8-aligned slot while the caller had put it at the 4-aligned one. */
#include <stdio.h>
#include <stdarg.h>

#pragma pack(push, 4)
struct F
{
  long long x;
};
#pragma pack(pop)

typedef struct
{
  long long x;
} __attribute__((packed, aligned(4))) P;

__attribute__((noinline)) void v(int k, ...)
{
  va_list ap;
  va_start(ap, k);
  struct F f = va_arg(ap, struct F);
  int w = va_arg(ap, int);
  va_end(ap);
  printf("%lld %d\n", (long long)f.x, w);
}

__attribute__((noinline)) void v2(int k, ...)
{
  va_list ap;
  va_start(ap, k);
  P p = va_arg(ap, P);
  long long l = va_arg(ap, long long);
  va_end(ap);
  printf("%lld %lld\n", (long long)p.x, l);
}

__attribute__((noinline)) void run(long long b, int w)
{
  struct F f = {b};
  v(0, f, w);
}

__attribute__((noinline)) void run2(long long b, long long c)
{
  P p = {b};
  v2(0, p, c);
}

int main(void)
{
  run(123456789014LL, 14);
  run2(5000000000LL, 6000000000LL);
  return 0;
}
