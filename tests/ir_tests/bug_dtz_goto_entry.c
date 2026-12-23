/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `ssa:decrement_to_zero` rewrites a loop whose counter init a `goto` into the loop skips: the loop runs `limit` times instead of `limit - i0` */
#include <stdio.h>
volatile int g;
__attribute__((noinline)) int h(int x) { return x + 1; }
__attribute__((noinline)) int f(int c) {
  int i = 7, s = 0;
  if (c) goto L;
  i = 0;
L:
  for (; i < 10; ++i) { s += h(0); g++; }
  return s;
}
int main(void) { printf("%d\n", f(1)); return 0; }
