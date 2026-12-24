/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_const_sim: a store through a pointer before the loop set the pointer's
 * own slot, and writes to a variable left its old constant in place. */
#include <stdio.h>
#include <stdio.h>

#define cell cell_0
#define f f_0
#define get get_0
#define main main_0
static int cell[4] = {9,9,9,9};
__attribute__((noinline)) int *get(int k){ return &cell[k&3]; }
__attribute__((noinline)) unsigned f(int k){
  int *p; unsigned x = 1; int i;
  *(p = get(k)) = 0;
  for (i = 0; i < 7; i++) x = x * 3 + (unsigned)p;
  return x - 1093u * (unsigned)p - 2187u;
}
int main(void){ unsigned r=f(1); printf("%u %d\n",r,cell[1]); return 0; }
#undef cell
#undef f
#undef get
#undef main

#define f f_1
#define main main_1
__attribute__((noinline)) int f(int c) {
  int x = 1, s = 0, i;
  int *p = &x;
  *p = 7;
  for (i = 0; i < 5; i++) s = (s ^ (s << 1)) + x;
  return s;
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
#undef f
#undef main

#define h h_2
#define main main_2
#define NI __attribute__((noinline))
NI int h(void){ int v = 0; __builtin_memset(&v, 1, sizeof v); int c=0; while (v != 0) { c++; v = 0; } return c; }
int main(void){ printf("%d\n", h()); return 0; }
#undef h
#undef main

int main(void) {
  main_0();
  main_1();
  main_2();
  return 0;
}
