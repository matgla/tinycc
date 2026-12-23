/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A const object holding a label difference was folded to the 0 placeholder. */
#include <stdio.h>
__attribute__((noinline)) void h(int k)
{
  static void *t[2];
  static const int d = &&b - &&a;
  t[0] = &&a;
  t[1] = &&b;
  printf("%d %d\n", (int)((char *)t[1] - (char *)t[0]) == d, d != 0);
  goto *t[k];
a:
  printf("a\n");
  return;
b:
  printf("b\n");
}
int main(void)
{
  h(0);
  h(1);
  return 0;
}
