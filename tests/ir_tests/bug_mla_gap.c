/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* mla_fusion moved the sum up to the MUL past writes of the accumulator, reads
 * of the result, exits, joins, and stored a long sum back to "no vreg". */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(int a, int b, int s, int n) {
  int r = a * b + (s = s + n, s);
  s = s ^ 0x55;
  return r + s * 3;
}
int main(void) {
  printf("%d\n", f(3, 4, 5, 7));
  printf("%d\n", f(-9, 11, 100, -3));
  return 0;
}
#undef f
#undef main

#define g g_1
#define main main_1
__attribute__((noinline)) int g(int a, int b, int k, int seed) {
  int r = seed * 3 + 1;
  int x;
  r = a * b + (x = r, k);
  x = x + 1;
  return r * 100 + x;
}
int main(void) {
  printf("%d\n", g(-9, 11, 100, -3));
  printf("%d\n", g(5, 6, 7, 8));
  return 0;
}
#undef g
#undef main

#define f f_2
#define main main_2
__attribute__((noinline)) int f(int a, int b, int c, int go) {
  int r = 1000;
  int t = a * b;
#ifdef __arm__
  asm goto("cmp %0, #0\n\tbne %l1" : : "r"(go) : "cc" : out);
#else
  if (go)
    goto out;
#endif
  r = t + c;
out:
  return r;
}
int main(void) {
  printf("%d\n", f(3, 4, 5, 0));
  printf("%d\n", f(3, 4, 5, 1));
  return 0;
}
#undef f
#undef main

#define h1 h1_3
#define h5 h5_3
#define main main_3
unsigned long long g = 0x1111111111111111ULL;
__attribute__((noinline)) void h1(unsigned a, unsigned b) { g = 100 + (unsigned long long)(a + 1) * (b ^ 3); }
__attribute__((noinline)) unsigned h5(unsigned a, unsigned b) { g = 100 + (unsigned long long)(a + 1) * (b ^ 3); return a * 7u; }
int main(void) {
  h1(0xfffffffeu, 0x80000001u);
  printf("%llu\n", g);
  return 0;
}
#undef h1
#undef h5
#undef main

#define f f_4
#define main main_4
__attribute__((noinline)) int f(int a, int b, int n, int k) {
  int t = a * b;
  int r, i = 0, s = 0;
  do {
    r = t + n;
    s += r ^ i;
    r = i * 5;
    i++;
  } while (i < k);
  return r + s;
}
int main(void) {
  printf("%d\n", f(3, 4, 5, 4));
  printf("%d\n", f(-9, 11, 3, 2));
  return 0;
}
#undef f
#undef main

int main(void) {
  main_0();
  main_1();
  main_2();
  main_3();
  main_4();
  return 0;
}
