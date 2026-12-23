/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* param_nocapture follows a pointer stored in a frame word along a CFG without the longjmp edge */
#include <stdio.h>
#include <setjmp.h>
struct R { int a[64]; };
static jmp_buf jb;
int *g;
__attribute__((noinline)) static void keep(int *p) {
  volatile struct { int *w; } s;
  s.w = 0;
  if (setjmp(jb)) { g = s.w; return; }
  s.w = p;
  longjmp(jb, 1);
}
__attribute__((noinline)) struct R f(int k) {
  struct R t, u;
  for (int i = 0; i < 64; i++) t.a[i] = k + i;
  keep(&t.a[0]);
  u = t;
  u.a[0] = 70;
  u.a[1] = *g;
  return u;
}
int main(void) { struct R r = f(5); printf("%d %d\n", r.a[0], r.a[1]); return 0; }
