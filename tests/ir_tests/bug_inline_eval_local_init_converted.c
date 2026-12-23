/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A folded inline body kept a local's initializer unconverted:
 * `unsigned char c = 300` stayed 300. */
#include <stdio.h>
static inline int f1(int x)
{
  unsigned char c = 300;
  return c + x;
}
static inline int f2(int x)
{
  signed char c = 200;
  return c + x;
}
static inline int f3(int x)
{
  short c = 70000;
  return c + x;
}
static inline int f4(int x)
{
  _Bool b = 5;
  return b + x;
}
int main(void)
{
  printf("%d %d %d %d\n", f1(0), f2(0), f3(0), f4(0));
  return 0;
}
