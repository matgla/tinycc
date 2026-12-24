/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The SUBS+IT peephole compared with the address of a constant-address read, not
 * with what is there. */
#include <stdio.h>
#define MEM (*(volatile int *)0x20000000)
#ifdef __arm__
__attribute__((noinline)) int ne(int x) { return x == *(int *)0x20000000 ? 0 : 1; }
__attribute__((noinline)) int rd(void) { return MEM; }
__attribute__((noinline)) int check(int x) { return ne(x) == (x != rd()); }
#else
__attribute__((noinline)) int check(int x) { return x != 0; }
#endif
int main(void)
{
  printf("%d\n", check(0x20000000));
  return 0;
}
