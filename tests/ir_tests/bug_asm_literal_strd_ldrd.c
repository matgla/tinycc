/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* asm: pc-relative strd, a non-register ldrd operand and a numeric literal address were accepted. */
#include <stdio.h>

#if defined BAD1
void f(void)
{
  __asm__ volatile("strd r0, r1, 1f\n\t.balign 4\n1:\n\t.word 1, 2");
}
#elif defined BAD2
void f(void)
{
  __asm__ volatile("1:\n\tldrd r0, #5, 1b");
}
#elif defined BAD3
void f(void)
{
  __asm__ volatile("ldr r0, 16");
}
#elif defined OK
static __attribute__((naked, used)) void g(void)
{
  __asm__ volatile("ldrd r0, r1, 1f\n\tldr r0, 1f\n\tb 2f\n\t.balign 4\n1:\n\t.word 1, 2\n2:\n\tbx lr");
}
int main(void)
{
  printf("ok\n");
  return 0;
}
#endif
