/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A function named by an asm string cut between two literals was still made to
 * return in r0/r1.  Fix: adjacent literals are scanned as one string. */
#include <stdio.h>
typedef struct
{
  int a, b;
} P;

static P __attribute__((noinline)) foo(int x)
{
  P p = {x + 1, x * 3};
  return p;
}

int __attribute__((noinline)) user(int x)
{
  P a = foo(x);
  __asm__ volatile(".glo"
                   "bal fo"
                   "o");
  return a.a + a.b;
}

int main(void)
{
  printf("%d\n", user(5));
  return 0;
}
