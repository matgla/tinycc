/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* %Q, %R and %H (the low word, the high word and the second register of a
   64-bit operand) were no operand modifiers: "invalid operand reference". */
#include <stdio.h>
__attribute__((noinline)) unsigned long long f(void)
{
  unsigned long long v;
  __asm__("mov %Q0, #5\n\tmov %R0, #1" : "=r"(v));
  return v;
}
__attribute__((noinline)) unsigned g(unsigned long long x)
{
  unsigned r;
  __asm__("mov %0, %H1" : "=r"(r) : "r"(x));
  return r;
}
__attribute__((noinline)) unsigned long long add(unsigned long long a, unsigned long long b)
{
  __asm__("adds %Q0, %Q0, %Q1\n\tadc %R0, %R0, %R1" : "+r"(a) : "r"(b) : "cc");
  return a;
}
__attribute__((noinline)) unsigned k(void)
{
  unsigned r;
  __asm__("movw %0, %Q1\n\tadd %0, %0, %R1" : "=r"(r) : "i"(0x700000003ULL));
  return r;
}
__attribute__((noinline)) int q32(int a) { int r; __asm__("mov %0, %Q1" : "=r"(r) : "r"(a)); return r; }
int main(void)
{
  printf("%llx %x\n", f(), g(0x700000003ULL));
  printf("%llx %x %d\n", add(0xffffffffULL, 0x500000001ULL), k(), q32(9));
  return 0;
}
