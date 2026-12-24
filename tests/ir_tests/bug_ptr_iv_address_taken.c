/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ptr_iv_exit_subst: a pointer whose address is taken is written by calls and
 * stores through it, so its exit value is not init + step * trips. */
#include <stdio.h>
#include <stdio.h>

#define bump bump_0
#define f f_0
#define main main_0
__attribute__((noinline)) void bump(int **pp) { (*pp)++; }
__attribute__((noinline)) int f(void) {
  int a[32]; int *p = a; int i = 0;
  do {
    bump(&p);
    p++;
    i++;
  } while (i < 10);
  return (int)(p - a);
}
int main(void) { printf("%d\n", f()); return 0; }
#undef bump
#undef f
#undef main

#define bump bump_1
#define f f_1
#define main main_1
__attribute__((noinline)) void bump(int **pp) { (*pp)++; }
__attribute__((noinline)) int f(void) {
  int a[32]; int *p = a; int i;
  int **volatile h; h = &p;
  for (i = 0; i < 10; i++) p++;
  bump(h);
  return (int)(p - a);
}
int main(void) { printf("%d\n", f()); return 0; }
#undef bump
#undef f
#undef main

int main(void) {
  main_0();
  main_1();
  return 0;
}
