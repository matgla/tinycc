/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_eliminate applied one trip count to every IV, although an exit test in
 * the middle of the body lets the updates ahead of it run once more than the
 * ones behind it. All updates must lie on one side of the test. */
#include <stdio.h>
#define NI __attribute__((noinline))
NI int f(void) { int s = 0, i = 0; for (;;) { s += 3; if (i >= 100) break; i++; } return s; }
NI int g(void) { int i = 0, s = 0; for (;;) { i++; if (i >= 100) break; s += 3; } return s * 1000 + i; }
NI int h(int n) { int s = 0, i = 0; if (i < n) for (;;) { s += 3; if (i >= n) break; i++; } return s; }
NI int k(void) { int s = 0, i = 0; for (;; i++) { s += 3; if (i >= 100) break; } return s * 1000 + i; }
NI int l(int n) { int s = 0, i = 0; if (i < n) for (;; i++) { s += 3; if (i >= n) break; } return s * 1000 + i; }
int main(void) { printf("%d %d  %d %d  %d  %d %d\n", f(), g(), h(5), h(-5), k(), l(5), l(-5)); return 0; }
