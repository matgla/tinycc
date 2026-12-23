/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ir_opt_eval_const_u64 reads a loop-carried variable as constant when its address is taken after the use */
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f(const char *a, const char *b, int rounds)
{
  unsigned n = 1;
  unsigned *p = 0;
  int r = 0;
  for (int i = 0; i < rounds; i++)
  {
    r += memcmp(a, b, n) != 0;
    p = &n;
    *p = 0;
  }
  return r;
}
/* the same through strncmp's length: 0 on the first trip, 1 after the store */
__attribute__((noinline)) int g(const char *a, const char *b, int rounds)
{
  unsigned n = 0;
  unsigned *p = 0;
  int r = 0;
  for (int i = 0; i < rounds; i++)
  {
    r += strncmp(a, b, n) != 0;
    p = &n;
    *p = 1;
  }
  return r;
}
int main(void)
{
  printf("%d %d\n", f("ba", "ca", 3), g("ba", "ca", 3));
  return 0;
}
