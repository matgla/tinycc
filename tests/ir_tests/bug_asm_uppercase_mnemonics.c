/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* GNU as reads ARM mnemonics in upper case (`ADD`, `IT HI`, `ADDHI`); the
 * tables are lower case and "ADD" never reached TOK_ASM_add. */
#include <stdio.h>

__attribute__((noinline)) int m0(int a, int b)
{
  int r;
  __asm__ volatile("ADD %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}

__attribute__((noinline)) int m1(int a, int b)
{
  int r = 0;
  __asm__ volatile("cmp %1, %2\n\tIT HI\n\tADDHI %0, %1, #2" : "+r"(r) : "r"(a), "r"(b) : "cc");
  return r;
}

__attribute__((noinline)) int m2(int a)
{
  int r;
  __asm__ volatile("MOV %0, %1\n\tADDS %0, %0, #1" : "=r"(r) : "r"(a) : "cc");
  return r;
}

int main(void)
{
  printf("%d %d %d %d\n", m0(4, 5), m1(7, 3), m1(1, 3), m2(9));
  return 0;
}
