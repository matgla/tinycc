/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A counter or accumulator whose address is taken, or which a nested function
 * captures, is written and read through pointers and the static chain: it is
 * no induction variable, so its loop is neither eliminated nor unrolled. */
#include <stdio.h>
#define NI __attribute__((noinline))
int *gp;
NI void reg(int *p) { gp = p; }
NI int get(void) { return *gp; }
NI void set(int *p) { *p = 3; }
NI void bump(int *x) { *x += 1; }
NI int a(void) { int s = 0, i; reg(&s); s = 0; for (i = 0; i < 100; i++) s += 3; return get(); }
NI int b(void) { int s = 0, i = 0; set(&i); for (; i < 100; i++) s += 3; return s; }
NI int c(int n) { int s = 0, i = 0; set(&i); for (; i < n; i++) s += 3; return s; }
NI int d(int n) { int s = 0, i = 0; set(&s); for (; i < n; i++) s += 3; return s; }
NI int e(void) { int i = 0; NI void up(void) { i = 90; } up(); for (; i < 700; i += 7); return i; }
NI int f(void) { int s = 0, i = 0; NI int cur(void) { return s; } for (; i < 100; i++) s += 3; return cur(); }
NI int g(int k) { int i, x = 0, s = 0; int *p = k ? &i : &x; for (i = 0; i < 4; i++) { *p = 10; s += 1; } return s * 1000 + i; }
NI int h(void) { int a[32]; int *p = a; int i = 0; do { bump(&i); p++; i++; } while (i < 10); return (int)(p - a); }
int main(void) {
  printf("%d %d %d %d\n", a(), b(), c(10), d(10));
  printf("%d %d\n", e(), f());
  printf("%d %d\n", g(1), g(0));
  printf("%d\n", h());
  return 0;
}
