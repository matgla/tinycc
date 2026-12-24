/*
 *  TCC Tests - inliner name scan: a for-declared name closes inside ({ })
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* inline_body_scan_names closed a name declared in a braceless `for` header
 * at the first `;` of paren depth 0.  Inside a statement expression the paren
 * depth is 1, so the name stayed declared after the for statement, and the
 * later read of the global `x` was taken for the for's own variable (not
 * free).  Then B, which has its own `x`, was allowed to absorb A, and A's
 * `x` bound to B's. */
#include <stdio.h>

int x = 100;

static inline int A(int k)
{
  return ({
    int r = k;
    for (int x = 0; x < 2; x++)
      r += x;
    r + x;
  });
}
static inline int B(int k)
{
  int x = 7;
  return A(k) + x;
}
__attribute__((noinline)) int run(int k) { return B(k); }

/* the for's own variable is still the one read inside its body */
static inline int C(int k)
{
  return ({
    int r = k;
    for (int x = 0; x < 3; x++)
      r += x;
    r;
  });
}
static inline int D(int k)
{
  int x = 7;
  return C(k) + x;
}
__attribute__((noinline)) int run2(int k) { return D(k); }

int main(void)
{
  printf("%d\n", run(1));
  printf("%d\n", run2(1));
  return 0;
}
