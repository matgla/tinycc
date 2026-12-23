/*
 *  TCC Tests - a block's VLA lives until its cleanups have run
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* prev_scope released the block's variable-length arrays (vla_leave) before
 * it ran the block's cleanups, so a cleanup that reads a VLA (here through a
 * pointer in the cleaned object) found the stack already given back and
 * overwritten by the cleanup function's own frame.  leave_scope (break,
 * continue, return) had the right order. */
#include <stdio.h>

struct H
{
  int *p;
  int n;
};
static int seen;

__attribute__((noinline)) void done(struct H *h)
{
  volatile int scratch[32];
  for (int i = 0; i < 32; i++)
    scratch[i] = -7;
  for (int i = 0; i < h->n; i++)
    seen += h->p[i];
}

__attribute__((noinline)) void run(int n)
{
  {
    int a[n];
    for (int i = 0; i < n; i++)
      a[i] = i + 1;
    struct H h __attribute__((cleanup(done))) = {a, n};
  }
}

__attribute__((noinline)) int ret(int n)
{
  int a[n];
  for (int i = 0; i < n; i++)
    a[i] = 2 * i;
  struct H h __attribute__((cleanup(done))) = {a, n};
  return n;
}

int main(void)
{
  run(8);
  printf("%d\n", seen);
  seen = 0;
  printf("%d\n", ret(5));
  printf("%d\n", seen);
  return 0;
}
