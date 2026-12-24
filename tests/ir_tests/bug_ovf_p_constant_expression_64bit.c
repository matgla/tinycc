/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* __builtin_{add,sub,mul}_overflow_p with constant operands is a constant
 * expression (gcc): a static initializer, an enumerator, a _Static_assert.
 * The 64-bit path spilled its operands to temporaries and was refused. */
#include <stdio.h>

static int s1 = __builtin_add_overflow_p(1LL << 62, 1LL << 62, 0LL);
static int s2 = __builtin_add_overflow_p(1LL << 62, 1LL << 61, 0LL);
static int s3 = __builtin_mul_overflow_p(1LL << 32, 1LL << 32, 0LL);
static int s4 = __builtin_mul_overflow_p(1LL << 31, 1LL << 31, 0LL);
static int s5 = __builtin_sub_overflow_p(0LL, 1LL, 0ULL);
static int s6 = __builtin_add_overflow_p(1LL << 62, 1LL << 62, 0ULL);
static int s7 = __builtin_add_overflow_p(1LL << 40, 1, (short)0);
static int s8 = __builtin_add_overflow_p(200, 100, (unsigned char)0);
static int s9 = __builtin_mul_overflow_p(-1LL, -9223372036854775807LL - 1, 0LL);

_Static_assert(__builtin_add_overflow_p(1LL << 62, 1LL << 62, 0LL), "ovf");
_Static_assert(!__builtin_add_overflow_p(1LL << 40, 1LL, 0LL), "no ovf");

int main(void)
{
  enum
  {
    E = __builtin_add_overflow_p(1LL << 40, 1, 0),
    F = __builtin_add_overflow_p(1LL << 40, 1, 0LL)
  };
  printf("%d %d %d %d %d\n", s1, s2, s3, s4, s5);
  printf("%d %d %d %d\n", s6, s7, s8, s9);
  printf("%d %d\n", E, F);
  return 0;
}
