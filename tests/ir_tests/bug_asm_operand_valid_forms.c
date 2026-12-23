/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The forms the checks above must keep accepting: cpsid/cpsie flags in either
 * case, bfi/ubfx at the edges of the register. */
#include <stdio.h>

void f(void)
{
  __asm__ volatile("cpsid I\n\tcpsie F\n\tcpsid if\n\tcpsie IF");
}

__attribute__((noinline)) int g(int a)
{
  int r = 0;
  __asm__ volatile("bfi %0, %1, #4, #8\n\tubfx %1, %0, #2, #30" : "+r"(r), "+r"(a));
  return r + a;
}

__attribute__((noinline)) int e(int a)
{
  int r = 0;
  __asm__ volatile("bfi %0, %1, #0, #32\n\tubfx %1, %0, #31, #1" : "+r"(r), "+r"(a));
  return r + a;
}

int main(void)
{
  printf("%d %d %d\n", g(0xff), g(3), e(-1));
  return 0;
}
