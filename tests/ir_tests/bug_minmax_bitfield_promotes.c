/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* @max of a narrow unsigned bit-field and an int was rejected as a
 * signed/unsigned mix: the field promotes to int. */
#include <stdio.h>
#ifdef __TINYC__
#define MX(a, b) @max(a, b)
#else
#define MX(a, b)                                                               \
  ({                                                                           \
    int _a = (a);                                                              \
    int _b = (b);                                                              \
    _a >= _b ? _a : _b;                                                        \
  })
#endif
struct bf
{
  unsigned y : 3;
};
__attribute__((noinline)) int k1(struct bf s, int i)
{
  return MX(s.y, i);
}
__attribute__((noinline)) int k2(struct bf s, int i)
{
  return MX(i, s.y);
}

int main(void)
{
  struct bf s = {5};
  printf("%d %d %d\n", k1(s, -3), k2(s, -3), k1(s, 9));
  return 0;
}
