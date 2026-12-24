/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_eliminate: any `T = iv` ahead of the IV's ADD was taken for the
 * copy-through temporary and deleted, also `x = id(i)`. Only the copy the ADD
 * itself reads may be skipped. */
#include <stdio.h>
static inline int id(int v) { return v; }
__attribute__((noinline)) int f(void) { int i = 0, x = 7; for (; i < 100;) { x = id(i); i = i + 1; } return x * 1000 + i; }
__attribute__((noinline)) int g(int n) { int i = 0, x = 7; for (; i < n;) { x = id(i); i = i + 1; } return x * 1000 + i; }
__attribute__((noinline)) int h(void) { int i = 0, x = 7; while (i < 100) x = i++; return x * 1000 + i; }
int main(void) { printf("%d %d %d\n", f(), g(10), h()); return 0; }
