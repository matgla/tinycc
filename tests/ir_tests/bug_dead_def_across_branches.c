/*
 *  TCC IR - dead TEMP definitions past a branch
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ir/dead_def.c drops a definition overwritten on every path before a read,
 * following branches.  A value read on one path only, or around a loop's
 * back edge, must stay. */
#include <stdint.h>
#include <stdio.h>

volatile int vsink;

__attribute__((noinline)) int opaque(int x)
{
  return x + vsink;
}

/* Read on the failure path only. */
__attribute__((noinline)) int one_path(int c, int v)
{
  int e = 7;
  if (opaque(c))
    e = opaque(v);
  return e;
}

/* Overwritten on both sides of the branch: dead. */
__attribute__((noinline)) int both_paths(int c, int v)
{
  int e = 3;
  if (opaque(c))
    e = opaque(v);
  else
    e = opaque(v + 1);
  return e;
}

/* The initial value read around the back edge. */
__attribute__((noinline)) int loop_carried(int n)
{
  int acc = 5, i;
  for (i = 0; i < n; i++)
    acc = opaque(acc) * 2;
  return acc;
}

/* Overwritten inside the loop before each read, read after it too. */
__attribute__((noinline)) int loop_after(int n)
{
  int t = 9, i, s = 0;
  for (i = 0; i < n; i++)
  {
    t = opaque(i);
    s += t;
  }
  return s + t;
}

/* Read on a switch arm only. */
__attribute__((noinline)) int switched(int k, int v)
{
  int r = 11;
  switch (opaque(k))
  {
  case 0:
    r = opaque(v);
    break;
  case 1:
    r = opaque(v) + 1;
    break;
  case 2:
  case 3:
  case 4:
  case 5:
    break;
  default:
    r = 2;
  }
  return r;
}

int main(void)
{
  printf("one_path: %d %d\n", one_path(0, 4), one_path(1, 4));
  printf("both_paths: %d %d\n", both_paths(0, 4), both_paths(1, 4));
  printf("loop_carried: %d %d\n", loop_carried(0), loop_carried(3));
  printf("loop_after: %d %d\n", loop_after(0), loop_after(4));
  printf("switched: %d %d %d %d\n", switched(0, 4), switched(1, 4), switched(3, 4), switched(9, 4));
  return 0;
}
