/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_eliminate, symbolic limit: the closed form was a SELECT over the guard's
 * flags, written where the limit might not be defined yet, and it dropped the
 * inits other paths need. The guard now stays and the closed form is written
 * into the emptied body; it is only taken for a guard on the loop's own test. */
#include <stdio.h>
#define NI __attribute__((noinline))
/* the limit is defined after the counter's init */
NI int a(short n) { int s = 0; for (int i = 0; i < n; i++) s += 3; return s; }
NI int b(int n, int k) { int i = 0; n = n * k + 1; int s = 0; for (; i < n; i++) s += 3; return s; }
NI int c(int n, int k) { int s = 0, i = 0; if (k) goto out; for (; i < n; i++) s += 3; out: return s; }
/* the skipping path goes elsewhere */
NI int d(int n) { int s = 0, i = 0; if (i < n) { do { s += 3; i++; } while (i < n); return s + 1; } return s + 200; }
/* s is zeroed after the test: the skipping path has 7 */
NI int e(int n) { int s = 7, i = 0; if (i < n) { s = 0; do { s += 3; i++; } while (i < n); } return s; }
NI int f(int k, int n, int m) { int s = 0, i = 0; if (k) goto out; for (; i < n; i++) s += 3; out: return s * m + k + n; }
/* the guard is another test */
NI int g(int n) { int i = 0, s = 0; if (i < (n >> 2)) do { s += 3; i++; } while (i < n); return s; }
NI int h(int n) { int i = 0, s = 0; if (i < n) { n = n + 5; do { s += 3; i++; } while (i < n); } return s; }
/* the counter is read after the loop */
NI int j(int n) { int s = 0, i = 0; for (; i < n; i++) s += 3; return s * 1000 + i; }
/* ... and before it, by the next round of an enclosing loop */
NI int l(int n, int m) { int i = 0, s = 0, t = 0; while (m--) { t += i; s = 0; for (i = 0; i < n; i++) s += 3; t ^= s; } return t; }
int main(void) {
  printf("%d %d  %d %d  %d\n", a(5), a(-5), b(-5, -2), b(5, -2), c(5, 0));
  printf("%d %d  %d %d  %d\n", d(5), d(-5), e(5), e(-5), f(1, 7, 10));
  printf("%d %d  %d %d  %d\n", g(2), h(10), j(5), j(-5), l(5, 4));
  return 0;
}
