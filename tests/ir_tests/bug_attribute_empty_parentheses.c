/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* gcc and clang accept an empty argument list after any attribute name:
 * noinline() is noinline, nonnull() is nonnull.  tcc's handlers read the name
 * and left the '(' for the list parser, which wanted ',' or ')'. */
#include <stdio.h>
#include <stdlib.h>

__attribute__((nonnull())) int f(int *p);
__attribute__((returns_nonnull(), warn_unused_result())) int *g(int *p);
__attribute__((noinline())) void h(void);
__attribute__((malloc())) void *m(int n);
__attribute__((noreturn())) void die(void);
__attribute__((pure())) int pr(int a);
__attribute__((unused(), used())) static int u;
__attribute__((aligned(8))) int al;
__attribute__((noinline(), unused)) static int mixed(int a) { return a + 1; }

int f(int *p) { return *p + 1; }
int *g(int *p) { return p; }
void h(void) { printf("h\n"); }
void *m(int n) { return malloc(n); }
void die(void) { exit(0); }
int pr(int a) { return a * 2; }

int main(void)
{
  int v = 4;
  void *q = m(8);
  printf("%d %d %d %d\n", f(&v), *g(&v), pr(3), mixed(9));
  h();
  free(q);
  die();
}
