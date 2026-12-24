/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* mode() written before `long` or a typedef name was overwritten by it. */
#include <stdio.h>
#include <stdint.h>
typedef unsigned u32;
struct S { __attribute__((mode(QI))) u32 a; __attribute__((mode(DI))) int32_t d; __attribute__((mode(QI))) long c; };
typedef __attribute__((mode(DI))) int32_t T1;
typedef __attribute__((mode(DI))) long T2;
static __attribute__((noinline)) void p(__attribute__((mode(QI))) u32 a, __attribute__((mode(DI))) long b)
{
  printf("%d %d %u %d\n", (int)sizeof a, (int)sizeof b, (unsigned)a, (int)(b >> 4));
}
static __attribute__((noinline)) void f(int v)
{
  struct S s = {v, v, v};
  printf("%d %d %d %d\n", (int)sizeof s.a, (int)sizeof s.d, (int)sizeof s.c, (int)sizeof s);
  printf("%d %d\n", (int)sizeof(T1), (int)sizeof(T2));
  p(v, v);
}
int main(void)
{
  f(0x1234);
  return 0;
}
