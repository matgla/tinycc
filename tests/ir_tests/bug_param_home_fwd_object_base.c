/*
 *  TCC Tests - a parameter stored into the middle of a local array
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* param_home_fwd took `w[3] = a` for the parameter's home slot and deleted it:
 * it only looked for addresses inside the stored words, and `w + i` starts at
 * w[0], below them.  Then licm_field_ptr hoisted `*q` out of a loop that
 * assigns the variable q points to (`a++` is a plain definition of `a`, not a
 * store). */
#include <stdio.h>

__attribute__((noinline)) int by_pointer(int a, int i)
{
  int w[4];
  w[3] = a;
  int *p = w + i;
  return *p;
}

__attribute__((noinline)) int by_index(int a, int i)
{
  struct { int w[3]; } s;
  s.w[2] = a;
  return s.w[i];
}

__attribute__((noinline)) int two_homes(int a, int b, int i)
{
  int w[6];
  w[2] = a;
  w[4] = b;
  int *p = w + i;
  return p[0] * 100 + p[2];
}

__attribute__((noinline)) int reread_in_loop(int n)
{
  int a = 1, s = 0;
  int *p, *q;
  p = &a;
  for (int i = 0; i < n; i++) { q = p; s += *q; a++; }
  return s;
}

int main(void)
{
  printf("pointer %d\n", by_pointer(9, 3));
  printf("index %d\n", by_index(7, 2));
  printf("two %d\n", two_homes(3, 4, 2));
  printf("loop %d\n", reread_in_loop(4));
  return 0;
}
