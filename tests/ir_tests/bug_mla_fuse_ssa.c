/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* MUL+ADD fusion (SSA): an lvalue use loads through the product, and a
 * product with a second definition is not only the MUL's. */
#include <stdint.h>
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(uintptr_t base, uintptr_t b, int c) { return *(int *)(base * b) + c; }
int main(void) {
  int x[2] = {300, 4};
  printf("%d\n", f((uintptr_t)x, 1, 5));
  printf("%d\n", f((uintptr_t)&x[1], 1, 7));
  return 0;
}
#undef f
#undef main

#define g g_1
#define main main_1
void *keep;
__attribute__((noinline)) int g(int c, int a, int b, int x) {
  keep = &&L;
L:
  return (c ? x * 7 : a * b) + x;
}
int main(void) {
  printf("%d %d\n", g(1, 3, 4, 7), g(0, 3, 4, 7));
  printf("%d %d\n", g(1, -3, 4, 100), g(0, -3, 4, 100));
  return 0;
}
#undef g
#undef main

int main(void) {
  main_0();
  main_1();
  return 0;
}
