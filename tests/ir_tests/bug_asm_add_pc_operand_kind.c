/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* asm: add rd, pc shortcut took any operand kind with register number 15. */
#include <stdio.h>

#if defined BAD1
void f(void)
{
  __asm__ volatile("add r0, s15, #4");
}
#elif defined BAD2
void f(void)
{
  __asm__ volatile("add r0, p15, #4");
}
#elif defined BAD3
void f(void)
{
  __asm__ volatile("add r0, #15, #4");
}
#elif defined OK
static __attribute__((naked, used)) void g(void)
{
  __asm__ volatile("add r0, pc, #4\n\tbx lr");
}
int main(void)
{
  printf("ok\n");
  return 0;
}
#endif
