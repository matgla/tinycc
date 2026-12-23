/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* An address-taken label inside a statement expression was moved to the
 * deferred list twice and the compiler looped forever. */
#include <stdio.h>
__attribute__((noinline)) int g(int n)
{
  int r = ({
    __label__ y;
    void *q = &&y;
    (void)q;
  y:
    n + 1;
  });
  return r;
}
__attribute__((noinline)) int h(int n)
{
  int r = ({
    __label__ a, b;
    static void *t[2];
    t[0] = &&a;
    t[1] = &&b;
    goto *t[n & 1];
  a:
    n += 10;
  b:
    n + 1;
  });
  return r;
}

int main(void)
{
  printf("%d %d %d\n", g(2), h(2), h(3));
  return 0;
}
