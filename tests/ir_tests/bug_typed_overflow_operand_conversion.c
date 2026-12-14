/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

/* overflow.c -- Overflow-checked arithmetic builtins.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

/* The typed overflow builtins convert their operands to their parameter type
 * (gen/builtin/overflow.c computed with the operands' own types). */

#include <stdio.h>

volatile long long wide = 0x100000001LL;
volatile int minus = -1;
volatile unsigned char small = 200;

int main(void)
{
  int s = 0;
  unsigned u = 0;
  int o;

  o = __builtin_sadd_overflow(wide, 0, &s);
  printf("sadd %d %d\n", o, s);
  o = __builtin_ssub_overflow(0, wide, &s);
  printf("ssub %d %d\n", o, s);
  o = __builtin_smul_overflow(wide, wide, &s);
  printf("smul %d %d\n", o, s);
  o = __builtin_uadd_overflow(minus, 0, &u);
  printf("uadd %d %u\n", o, u);
  o = __builtin_usub_overflow(wide, small, &u);
  printf("usub %d %u\n", o, u);
  o = __builtin_umul_overflow(wide, 3, &u);
  printf("umul %d %u\n", o, u);
  /* the generic ones keep the operands' types */
  o = __builtin_add_overflow(wide, 0, &s);
  printf("add %d %d\n", o, s);
  o = __builtin_add_overflow(minus, 0, &u);
  printf("addu %d %u\n", o, u);
  return 0;
}
