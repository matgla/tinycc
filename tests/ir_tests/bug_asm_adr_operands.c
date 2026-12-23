/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* asm: adr took sp/pc as destination and encoded a number as #0. */
#include <stdio.h>

#if defined BAD1
void f(void)
{
  __asm__ volatile("1:\n\tadr sp, 1b");
}
#elif defined BAD2
void f(void)
{
  __asm__ volatile("adr r0, 16");
}
#elif defined OK
static __attribute__((naked, used)) void g(void)
{
  __asm__ volatile("1:\n\tadr r0, 1b\n\tbx lr");
}
int main(void)
{
  printf("ok\n");
  return 0;
}
#endif
