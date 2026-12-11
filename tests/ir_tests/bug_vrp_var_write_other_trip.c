/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

/* ssa:vrp proves `v <= y` for a VAR's value (a slot SSA leaves in memory: an
 * inlined function's out parameter) from everything stored there.  The store
 * may be of an earlier trip, and its operand, or y, redefined since: a fact of
 * this trip says nothing about it (sv_write_is_current). */
#include <stdio.h>

int calls;
__attribute__((noinline)) int use(int a) { calls += a; return a & 1; }

/* o: the y of the trip before */
__attribute__((noinline)) unsigned last(const unsigned *p, int n)
{
  unsigned v, bad = 0;
  *&v = 0;
  for (int k = 0; k < n; k++)
  {
    unsigned y = p[k], o = v;
    if (o <= y) bad += 1; else bad += 100;
    *&v = y;
  }
  return bad;
}

/* the same, decided by the range y has in scope */
__attribute__((noinline)) unsigned range(const unsigned *p, int n)
{
  unsigned v, bad = 0;
  *&v = 0;
  for (int k = 0; k < n; k++)
  {
    unsigned y = p[k], o = v;
    if (y < 10)
    {
      if (o < 10) bad += 1; else bad += 100;
    }
    *&v = y;
  }
  return bad;
}

/* the read in one arm, the value on through a phi */
__attribute__((noinline)) unsigned arm(const unsigned *p, int n)
{
  unsigned v, bad = 0;
  *&v = 0;
  for (int k = 0; k < n; k++)
  {
    unsigned o = 0;
    if (use(k)) o = v;
    unsigned y = p[k];
    if (o <= y) bad += 1; else bad += 100;
    *&v = y;
  }
  return bad;
}

/* the store before the read, but not in every trip */
__attribute__((noinline)) unsigned skipped(const unsigned *p, int n)
{
  unsigned v, bad = 0;
  *&v = 0;
  for (int k = 0; k < n; k++)
  {
    unsigned y = p[k];
    if (use(k + 1)) *&v = y;
    if (v <= y) bad += 1; else bad += 100;
  }
  return bad;
}

/* the store of this trip */
__attribute__((noinline)) unsigned current(const unsigned *p, int n)
{
  unsigned v, bad = 0;
  for (int k = 0; k < n; k++)
  {
    unsigned y = p[k];
    if (use(k + 1)) *&v = y; else *&v = 0;
    if (v <= y) bad += 1; else bad += 100;
  }
  return bad;
}

int main(void)
{
  static const unsigned p[12] = {50, 1, 2, 50, 50, 3, 9, 1, 70, 2, 5, 4};
  printf("%u %u %u %u %u\n", last(p, 12), range(p, 12), arm(p, 12), skipped(p, 12), current(p, 12));
  return 0;
}
