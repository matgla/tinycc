/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `__builtin_mul_overflow` with a `_Bool` operand and a signed one into `unsigned long long` misses the negative-product overflow */
#include <stdio.h>
__attribute__((noinline)) int m1(int a, _Bool b, unsigned long long *r) { return __builtin_mul_overflow(a, b, r); }
__attribute__((noinline)) int m2(_Bool a, signed char b, unsigned long long *r) { return __builtin_mul_overflow(a, b, r); }
int main(void)
{
  unsigned long long r;
  int o = m1(-1, 1, &r);
  printf("%d %llx\n", o, r);
  o = m2(1, -3, &r);
  printf("%d %llx\n", o, r);
  return 0;
}
