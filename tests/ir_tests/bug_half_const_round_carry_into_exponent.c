/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The compile-time conversion of a constant to _Float16 (and an f16 literal)
 * returned infinity whenever rounding carried out of the mantissa; it bumps
 * the exponent, infinity only from the largest one.  The runtime sibling is
 * bug_half_round_carry_into_exponent. */
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) unsigned bits(_Float16 h)
{
  unsigned short u;
  memcpy(&u, &h, 2);
  return u;
}

int main(void)
{
  printf("%04x\n", bits((_Float16)1.99999f));
  printf("%04x\n", bits((_Float16)0.99999));
  printf("%04x\n", bits((_Float16)-3.99999));
  printf("%04x\n", bits(1.99999f16));
  printf("%04x\n", bits((_Float16)65519.0f));
  printf("%04x\n", bits((_Float16)65520.0f));
  return 0;
}
