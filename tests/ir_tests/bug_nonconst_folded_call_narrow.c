/*
 *  TCC Tests - Narrow results of calls folded to constants
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* try_inline_const_eval marks a folded call VT_NONCONST, whose bit is also
 * VT_MUSTCAST's high bit: a variadic argument read it as "must cast from long
 * long" and gen_cast crashed on the enum result (expr/indir.c).  Constants
 * never carry VT_MUSTCAST now, as in type/cast.c. */
#include <stdio.h>

static char one_c(void) { return 1; }
static short two_s(void) { return 2; }
static unsigned char big(void) { return 200; }
static signed char neg(void) { return -3; }
enum dir { NORTH = 1, EAST = 2, SOUTH = 4 };
static inline enum dir side(void) { return SOUTH; }

char c;
short s;
unsigned char u;
int i;

int main(void)
{
  c = one_c();
  s = two_s();
  u = big();
  i = neg();
  char lc = big();
  short ls = neg();
  unsigned char lu = neg();
  printf("%d %d %d %d %d %d %d %d\n", c, s, u, i, lc, ls, lu, one_c() + big());
  printf("%d %d %d %d\n", one_c(), big(), neg(), side());
  if (big() > 100 && neg() < 0 && (unsigned char)neg() == 253)
    printf("ok\n");
  return 0;
}
