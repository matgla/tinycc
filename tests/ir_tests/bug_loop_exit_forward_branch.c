/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* find_loop_exit_condition took a forward branch that stays inside the loop
 * for its exit test; a bottom test must jump back and fall out of the loop. */
#include <stdio.h>
__attribute__((noinline)) int f(void) {
  int a[16]; int *p = a; int i = 0; int s = 0;
  do {
    if (i >= 7)
      s += (int)(p - a);
    p++;
    i++;
  } while (i < 10);
  return s;
}
int main(void) { printf("%d\n", f()); return 0; }
