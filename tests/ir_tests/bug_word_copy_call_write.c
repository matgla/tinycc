/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* frame_word_copy merges two arrays although a call inside the run overwrites the source */
#include <stdio.h>
#include <string.h>
int g[4] = {11, 22, 33, 44};
int h[4] = {55, 66, 77, 88};
__attribute__((noinline)) void f(int i, unsigned n)
{
  int s[4], d[4];
  memcpy(s, g, n);
  memcpy(s, h, (d[0] = s[0], d[1] = s[1], d[2] = s[2], d[3] = s[3], n));
  printf("%d %d %d %d\n", d[i], d[i + 1], d[0], d[3]);
}
int main(void) { f(1, sizeof g); return 0; }
