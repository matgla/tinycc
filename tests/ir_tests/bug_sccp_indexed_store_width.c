/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:sccp gave a byte store through a pointer the width of the pointer. */
#include <stdio.h>
typedef struct
{
  char c;
  int v;
} __attribute__((packed)) P;
__attribute__((noinline)) void sinkp(P *p) { p->c ^= 0; }
__attribute__((noinline)) int a1(int k)
{
  P s;
  s.c = 1;
  s.v = 0x11223344;
  ((char *)&s)[1] = 7;
  int r = s.v;
  sinkp(&s);
  return r + k;
}
int main(void)
{
  printf("%d %d\n", a1(0), a1(1));
  return 0;
}
