/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* __builtin_types_compatible_p kept the qualifiers of an array's element type. */
#include <stdio.h>
int main(void)
{
  printf("%d %d\n", __builtin_types_compatible_p(const int[3], int[3]),
         __builtin_types_compatible_p(volatile char[], char[]));
  printf("%d %d %d\n", __builtin_types_compatible_p(const int[2][3], int[2][3]),
         __builtin_types_compatible_p(const int *[3], int *[3]), __builtin_types_compatible_p(int[3], int[4]));
  return 0;
}
