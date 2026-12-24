/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:sccp saw no loop around a computed goto and forwarded a stale slot. */
#include <stdio.h>
__attribute__((noinline)) int f(const unsigned char *p, int k)
{
  static void *t[] = {&&add, &&set, &&out};
  int a[4];
  int s = 0;
  a[0] = 5;
  a[1] = 1;
  a[2] = 2;
  a[3] = 3;
  goto *t[*p++];
add:
  if (a[0] == 5)
    s += 1;
  else
    s += 100;
  goto *t[*p++];
set:
  a[0] = 7;
  goto *t[*p++];
out:
  return s + a[k & 3];
}
int main(void)
{
  static const unsigned char c[] = {0, 1, 0, 0, 2};
  printf("%d\n", f(c, 1));
  return 0;
}
