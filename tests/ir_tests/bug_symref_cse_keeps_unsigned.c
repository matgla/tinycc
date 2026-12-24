/*
 *  TCC Tests - symref operand CSE keeps the access signedness
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa_opt_symref_operand_cse_rewrite_one replaces `*&sym` by `*Tn` once an
 * earlier `Tn = &sym` is in the block.  The rewritten operand must keep
 * is_unsigned (and is_complex): an unsigned char read through it was
 * extended as signed (200 read as -56).  Regression lock of a report the
 * source had already fixed. */
#include <stdio.h>

unsigned char g = 200;
signed char h = -3;
unsigned short us = 60000;
volatile int mode;

__attribute__((noinline)) int f(void)
{
  unsigned char *p = &g;
  signed char *q = &h;
  int r = (int)g;
  int r2 = h;
  if (mode)
    p = q;
  return r + r2 + (p != q);
}

__attribute__((noinline)) int f2(void)
{
  unsigned short *p = &us;
  int a = us;
  int b = us;
  if (mode)
    p = 0;
  return a + b + (p != 0);
}

int main(void)
{
  printf("%d\n", f());
  printf("%d\n", f2());
  return 0;
}
