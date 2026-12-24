/*
 *  TCC Tests - a bare _Complex is _Complex double
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* parse_btype_body ORed VT_COMPLEX into the default `int`, so `_Complex x` /
 * `__complex__ y` with no other type specifier was _Complex int (8 bytes, the
 * fraction dropped).  GNU C: it is _Complex double. */
#include <stdio.h>

__attribute__((noinline)) void f(double v)
{
  _Complex x = v;
  __complex__ y = v / 2;
  _Complex float cf = 1;
  _Complex int ci = 3;
  _Complex unsigned cu = 4;
  printf("%d %d\n", (int)sizeof x, (int)sizeof y);
  printf("%d %d\n", (int)(__real__ x * 4), (int)(__real__ y * 4));
  printf("%d %d %d\n", (int)sizeof cf, (int)sizeof ci, (int)sizeof cu);
  printf("%d\n", (int)__real__ ci + (int)__real__ cu);
}
int main(void)
{
  f(2.75);
  return 0;
}
