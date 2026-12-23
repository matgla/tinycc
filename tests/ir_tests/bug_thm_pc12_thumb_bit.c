/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* R_ARM_THM_PC12 literal load from a function symbol reads one byte late */
#include <stdio.h>
#include <stdint.h>
int later(int);
__attribute__((noinline)) int f(int a)
{
#ifdef __arm__
  unsigned r;
  const unsigned char *p;
  unsigned v;
  __asm__ volatile("ldr.w %0, later" : "=r"(r));
  p = (const unsigned char *)((uintptr_t)later & ~(uintptr_t)1);
  v = p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
  return (r == v) + a;
#else
  return 1 + a;
#endif
}
__attribute__((noinline)) int later(int x) { return x * 3 + 7; }
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", later(1));
  return 0;
}
