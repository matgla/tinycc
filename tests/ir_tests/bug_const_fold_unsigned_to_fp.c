/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* get_const_double/float read unsigned integer constants as signed. */
#include <stdio.h>
static inline __attribute__((always_inline)) double cs(unsigned s) { return __builtin_copysign(1.0, s); }
int main(void)
{
  printf("%g\n", (double)__builtin_copysignl(4000000000u, 1.0));
  printf("%f %f\n", cs(4294967295u), __builtin_copysign(1.0, 4294967295u));
  printf("%f\n", __builtin_copysign(3000000000u, 1.0));
  printf("%f\n", __builtin_copysign(1.0, (unsigned char)200));
  printf("%f\n", __builtin_copysign(1.0, 18446744073709551615ull));
  printf("%f\n", (double)__builtin_copysignf(1.0f, 4294967295u));
  printf("%f %f\n", __builtin_copysign(1.0, (signed char)-3), __builtin_copysign(1.0, -7));
  printf("%f\n", __builtin_copysign((_Bool)1, -1.0));
  return 0;
}
