/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* jumpif_invert NOPs a JUMP whose label `goto *p` reaches */
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int h(int a, int b, int sel){
  void *p = &&B;
  int r = 0, dead = 0;
  if (sel) goto *p;
  r = 3;
  if (a < b) { B: dead = a * 3; goto D; }
  r += 10;
  sink = r;
  D: r += 1000;
  return r + (dead & 0);
}
int main(void)
{
  for (int a = 0; a < 3; a++)
    for (int b = 0; b < 3; b++)
      for (int s = 0; s < 2; s++)
        printf("%d ", h(a, b, s));
  puts("");
  return 0;
}
