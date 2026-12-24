/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* frame_lifetimes: a struct result's temporary passed to a call is not escaped, and its bytes go to a later local */
#include <stdio.h>
struct S { int a[8]; };
static int *keep;
__attribute__((noinline)) struct S mk(int x) { struct S s; for (int i = 0; i < 8; i++) s.a[i] = x + i; return s; }
__attribute__((noinline)) int take(int *p) { keep = p; return 1; }
__attribute__((noinline)) int fill(int *p, int x) { for (int i = 0; i < 8; i++) p[i] = x; return 1; }
static int res; __attribute__((noinline)) int rd(void) { res = keep[3]; return 1; }
__attribute__((noinline)) int f(int x)
{
  int b[8];
  take(mk(x).a) && fill(b, 900 + x) && rd(); return res;
}
int main(void) { printf("%d\n", f(1)); return 0; }
