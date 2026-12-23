/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa_opt_compute_reachable_blocks treats an `asm goto` as fall-through only, so load_cse forwards a global across a block that only the asm goto enters */
#include <stdio.h>
#if defined(__x86_64__)
#define BEQ5(a, l) __asm__ goto("cmp $5, %0\n\tje %l1" ::"r"(a) : "cc" : l)
#else
#define BEQ5(a, l) __asm__ goto("cmp %0, #5\n\tbeq %l1" ::"r"(a) : "cc" : l)
#endif
int g;
__attribute__((noinline)) int f(int a, int c, int k)
{
  g = k + 10;
  if (c) {
    BEQ5(a, L);
    return 0;
  L:
    g = 100 + a;
  }
  return g;
}
int main(void)
{
  printf("%d %d %d\n", f(1, 0, 3), f(5, 1, 3), f(1, 1, 3));
  return 0;
}
