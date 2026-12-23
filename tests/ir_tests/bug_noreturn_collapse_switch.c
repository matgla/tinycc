/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* noreturn_collapse replaces a function by `b .` although a switch-table entry leaves it */
#include <stdio.h>
unsigned g;
__attribute__((noinline)) void f(int k)
{
  switch (k) {
  case 0: g = 1; /* fall through */
  case 1: g += 2; /* fall through */
  case 2: g += 3; /* fall through */
  case 3: g += 4; /* fall through */
  case 4: g += 5; /* fall through */
  default:
    for (;;) { g++; }
  case 5:
    ;
  }
}
int main(void)
{
  f(5);
  printf("g=%u\n", g);
  return 0;
}
