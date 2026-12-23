/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The soft-float compare helper is chosen from the second operand's bits, not from the relation */
#include <stdio.h>
struct S { char pad[156]; float f; };
struct S gs;
__attribute__((noinline)) int c_lt(float a) { return a < gs.f; }
__attribute__((noinline)) int c_le(float a) { return a <= gs.f; }
__attribute__((noinline)) int c_gt(float a) { return a > gs.f; }
__attribute__((noinline)) int c_ge(float a) { return a >= gs.f; }
__attribute__((noinline)) int c_eq(float a) { return a == gs.f; }
__attribute__((noinline)) int c_ne(float a) { return a != gs.f; }
int main(void) {
  float v[4]; int i; gs.f = 2.0f;
  v[0] = 3.0f; v[1] = 2.5f; v[2] = 4.0f; v[3] = 100.0f;
  for (i = 0; i < 4; i++) {
    if (i > 100) return 1;
    int a = c_lt(v[i]), b = c_le(v[i]), c = c_gt(v[i]);
    int d = c_ge(v[i]), e = c_eq(v[i]), f = c_ne(v[i]);
    printf("%d %d%d%d%d%d%d\n", i, a, b, c, d, e, f);
  }
  return 0;
}
