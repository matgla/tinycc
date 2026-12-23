/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Switch-IPC replay inserts instructions without moving switch-table targets */
#include <stdio.h>
int g;
__attribute__((noinline)) int f(int x) { g = x; return x + 1; }
__attribute__((noinline)) int c(int k)
{
  int r = f(5);
  switch (k) {
  case 0: r += 3; r ^= g; break;
  case 1: r += 11; r *= g; break;
  case 2: r -= g * 7; break;
  case 3: r += 77 + g; break;
  case 4: r *= g + 1; break;
  case 5: r += g * 3; break;
  case 6: r ^= 0x55 + g; break;
  case 7: r += k * g; break;
  }
  return r;
}
int main(void)
{
  for (int k = 0; k < 9; k++) { int r = c(k); printf("%d %d\n", r, g); }
  return 0;
}
