/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* parse_number accumulated a hex float exponent in an int that wrapped. */
#include <stdio.h>
int main(void)
{
  printf("%d %d\n", __builtin_isinf(0x1p4294967296) != 0, __builtin_isinf(-0x1p99999999999999999999) != 0);
  printf("%d %d\n", 0x1p-4294967296 == 0.0, 0x1p-99999999999999999999 == 0.0);
  printf("%g %g\n", 0x1.8p4, 0x1p-4);
  return 0;
}
