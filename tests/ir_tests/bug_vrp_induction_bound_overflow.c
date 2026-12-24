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

/* ssa:vrp's loop-phi induction turns "x >> k >= bound" into "x >= bound << k",
 * and again for each shift or division on the way.  The bound left int64 and
 * wrapped to one every value meets: a compare that does not hold was folded.
 * A bound no int32 meets is now false (sv_ind_vr).  kept() is the induction
 * that still has to work. */
#include <stdio.h>

__attribute__((noinline)) int sar(const int *p, int n)
{
  int x = 1, bad = 0;
  for (int k = 0; k < n; k++)
  {
    if (x < 1) bad += 100; else bad += 1;
    if (p[k] == 7) bad += 5;
    x = ((((((x >> 20) + 1) >> 20) + 1) >> 20) + 1) >> 20;
  }
  return bad;
}

__attribute__((noinline)) int quot(const int *p, int n)
{
  int x = 1, bad = 0;
  for (int k = 0; k < n; k++)
  {
    if (x < 1) bad += 100; else bad += 1;
    if (p[k] == 7) bad += 5;
    x = ((((x / 2000000011) + 1) / 2000000011) + 1) / 2000000011;
  }
  return bad;
}

/* the upper side: x > -1 from the second trip on */
__attribute__((noinline)) int upper(const int *p, int n)
{
  int x = -2, bad = 0;
  for (int k = 0; k < n; k++)
  {
    if (x > -2) bad += 100; else bad += 1;
    if (p[k] == 7) bad += 5;
    x = ((((((x >> 20) - 1) >> 20) - 1) >> 20) - 1) >> 20;
  }
  return bad;
}

__attribute__((noinline)) int kept(const int *p, int n)
{
  int x = 1000, bad = 0;
  for (int k = 0; k < n; k++)
  {
    if (x < 0) bad += 100; else bad += 1;
    if (p[k] == 7) bad += 5;
    x = (x >> 1) + 1;
  }
  return bad;
}

int main(void)
{
  static const int p[4] = {50, 1, 2, 50};
  printf("%d %d %d %d\n", sar(p, 4), quot(p, 4), upper(p, 4), kept(p, 4));
  return 0;
}
