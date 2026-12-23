/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* flat deref_indexed_fusion moves the load up to the ADD, above a store or call that writes the location */
#include <stdio.h>
int g[16];
__attribute__((noinline)) int sink(int a, int b) { return a * 3 + b; }
__attribute__((noinline)) int h(int *q) { *q = 7; return 0; }
__attribute__((noinline)) int f(int *p, int i) {
  return sink(*(p + (i << 2) + h(p + 4) * 0), 2);
}
int main(void) { g[1] = 3; int r = f(g, 1); printf("%d\n", r); return 0; }
