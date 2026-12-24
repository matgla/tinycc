/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* asm: a shift by a register was encoded as an immediate of its number. */
#include <stdio.h>

#if defined BAD1
void f(void)
{
  __asm__ volatile("pkhbt r0, r1, r2, lsl r3");
}
#elif defined BAD2
void f(void)
{
  __asm__ volatile("add r0, r1, r2, lsl r3");
}
#elif defined BAD3
void f(void)
{
  __asm__ volatile("and r0, r1, r2, asr r3");
}
#elif defined BAD4
void f(void)
{
  __asm__ volatile("ldr r0, [r1, r2, lsl r3]");
}
#elif defined OK
static __attribute__((naked, used)) void g(void)
{
  __asm__ volatile("mov r0, r1, lsl r2\n\tadd r0, r1, r2, lsl #3\n\tmovs r0, r1, lsr r2\n\tbx lr");
}
int main(void)
{
  printf("ok\n");
  return 0;
}
#endif
