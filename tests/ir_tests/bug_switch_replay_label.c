/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Switch-IPC replayed instructions carry orig_index 0 and break label addresses */
#include <stdio.h>
int g;
__attribute__((noinline)) int f(int x) { g = x; return x + 1; }
__attribute__((noinline)) int c(int k)
{
  static void *const t[] = { &&a, &&b };
  int r = k + 6; g = 5;
  goto *t[k];
a:
  r += f(7);
  return r + g;
b:
  r += f(9);
  return r * g;
}
int main(void) { for (int k = 0; k < 2; k++) { int r = c(k); printf("%d %d\n", r, g); } return 0; }
