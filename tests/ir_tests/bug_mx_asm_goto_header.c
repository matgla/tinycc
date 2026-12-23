/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:loop_unroll_midexit unrolls a loop that an `asm goto` enters at its header */
#include <stdio.h>
#define NI __attribute__((noinline))
NI int f(int c)
{
  int i, s = 0;
  if (c) {
    i = -3;
#ifdef __TINYC__
    asm goto("b %l0" : : : : H);
#else
    asm goto("jmp %l0" : : : : H);
#endif
  }
  i = 0;
H:
  for (;;) {
    s += 1;
    i++;
    if (i == 4) break;
    s ^= 2;
  }
  return s;
}
int main(void)
{
  printf("%d %d\n", f(0), f(1));
  return 0;
}
