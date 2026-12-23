/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (C) 2025-2026 Mateusz Stadnik <matgla@live.com>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
/* ssa:sccp: a loop closed only by a jump table (the dispatch laid out below the
 * case bodies) is in no reported loop, so a slot written in one case kept its
 * entry value in another.  A table that a later index reaches it from counts as
 * a back edge. */
#include <stdio.h>

__attribute__((noinline)) void g(int *p) { p[0] += 0; }

__attribute__((noinline)) int by_goto(int k)
{
  int a[2];
  int r;
  a[0] = 0;
  g(a);
  a[1] = 1;
L:
  switch (k)
  {
  case 1: r = a[1]; return r * 10 + a[0];
  case 0: a[1] = 5; k = 1; goto L;
  case 2: return 2;
  case 3: return 30;
  case 4: return 400;
  case 5: return 7;
  case 6: return 9;
  }
  return -1;
}

__attribute__((noinline)) int by_continue(int k)
{
  int a[2];
  a[0] = 6;
  g(a);
  a[1] = 1;
  for (;;)
    switch (k)
    {
    case 1: return a[1] * 10 + a[0];
    case 0: a[1] = 9; k = 1; continue;
    case 2: return 2;
    case 3: return 30;
    case 4: return 400;
    case 5: return 7;
    case 6: return 9;
    default: return -1;
    }
}

/* No cycle through the table: the fold is free to stay. */
__attribute__((noinline)) int one_shot(int k)
{
  int a[2];
  a[0] = 3;
  g(a);
  a[1] = 4;
  switch (k)
  {
  case 0: return a[1] + a[0];
  case 1: return a[1] * 2;
  case 2: return 2;
  case 3: return 30;
  case 4: return 400;
  case 5: return 7;
  case 6: return 9;
  }
  return -1;
}

int main(void)
{
  printf("%d %d\n", by_goto(0), by_goto(1));
  printf("%d %d\n", by_continue(0), by_continue(1));
  printf("%d %d\n", one_shot(0), one_shot(1));
  return 0;
}
