/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The write summary claims bytes that the function's inline asm reads before it writes them */
#include <stdio.h>
int seen;
__attribute__((noinline)) void set(int *p)
{
  int old;
#ifdef __TINYC__
  asm volatile("ldr %0, [%1]" : "=r"(old) : "r"(p) : "memory");
#else
  old = *p;
#endif
  *p = 1;
  seen = old;
}
__attribute__((noinline)) void f(int v) { int x[1]; x[0] = v; set(x); }
int main(void) { f(42); printf("%d\n", seen); return 0; }
