/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_const_sim read the flags of an integer compare as those of the float
 * compare before it. */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(void)
{
  int i, c = 0, n = 0;
  for (i = -4; i < 6; i++) {
    if ((double)i <= 2.0) c++;
    if (i & 4) n += 10;
    if (i == -2) n += 100;
    n++;
  }
  return c * 1000 + n;
}
int main(void) { printf("%d\n", f()); return 0; }
#undef f
#undef main

int main(void) {
  main_0();
  return 0;
}
