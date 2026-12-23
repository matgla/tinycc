/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_unroll dropped the counter's exit value when nothing behind the loop
 * in instruction order reads it -- the next round of an enclosing loop does. */
#include <stdio.h>
int a[10] = {9};
__attribute__((noinline)) void f(void) {
  int i;
  for (i = 0; i < 1;) {
    int b[3];
    for (i = 0; i < 1; i++)
      b[i] = a[i];
    a[0] = b[0];
  }
}
int main(void) { f(); printf("%d\n", a[0]); return 0; }
