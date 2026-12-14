/*
 *  TCC Tests - an instruction inserted by the CSE passes gets its own orig_index
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* global_deref_cse builds the load of `g` it hoists as a zeroed quad, and
 * gsym_cse_insert_before (opt/util/ir_insert.c) stored it as it was: with
 * orig_index 0, the key of the function's first instruction (`p | q`) in
 * every orig_index-keyed side table.  zero_half64's "high word unread" verdict
 * for the load landed on the OR as well, so the OR's high word was never
 * written and `*o` got a stale one.  g2 keeps the second CSE caller
 * (deref_operand_cse's shape: one global read through twice) in view. */
#include <stdio.h>

unsigned long long g = 0x1122334455667788ULL;
unsigned long long g2 = 0x8877665544332211ULL;

__attribute__((noinline)) void f(unsigned long long p, unsigned long long q, unsigned long long *o, int *a)
{
  unsigned long long t = p | q;
  *a = (int)(((g & 0xff) == 3) + ((g & 0xf00) == 0x700));
  *o = t;
}

__attribute__((noinline)) void f2(unsigned long long p, unsigned long long q, unsigned long long *o, int *a)
{
  unsigned long long t = p ^ q;
  *a = (int)(((g2 & 0xff) == 0x11) + ((g2 & 0xf00) == 0x200));
  *o = t;
}

int main(void)
{
  unsigned long long o = 0;
  int a = 0;
  f(0x7000000012345678ULL, 0x0000000500000003ULL, &o, &a);
  printf("%llx %d\n", o, a);
  f2(0x7000000012345678ULL, 0x0000000500000003ULL, &o, &a);
  printf("%llx %d\n", o, a);
  return 0;
}
