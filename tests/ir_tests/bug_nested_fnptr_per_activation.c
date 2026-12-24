/*
 *  TCC IR - a nested function's address carries the frame that took it
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

/* Taking a nested function's address stored the chain in one static slot per
 * nested function, so a recursive parent's inner activation overwrote it and
 * an outer pointer read the innermost frame ("rec 0").  Fix: each address
 * take writes a trampoline into the taking frame. */
#include <stdio.h>
#include <stdlib.h>

__attribute__((noinline)) int call(int (*f)(void)) { return f(); }

__attribute__((noinline)) int rec(int d)
{
  int mine = d;
  int get(void) { return mine; }
  int (*fp)(void) = get;
  int below = d > 0 ? rec(d - 1) : 0;
  return call(fp) * 10 + below;
}

/* a pointer made before deeper activations still reads its own frame */
__attribute__((noinline)) int keep(int d, int (**out)(void))
{
  int mine = d * 7;
  int get(void) { return mine; }
  *out = get;
  if (d > 0)
  {
    int (*inner)(void);
    int r = keep(d - 1, &inner);
    return r + call(*out);
  }
  return call(*out);
}

/* a sibling takes the address of a sibling: the chain is the parent's */
__attribute__((noinline)) int sibling(int base)
{
  int add(int x) { return base + x; }
  int twice(int x)
  {
    int (*f)(int) = add;
    return f(f(x));
  }
  return twice(1);
}

/* the usual case: a qsort comparator reading the parent's state */
__attribute__((noinline)) int sorted(int desc)
{
  int a[6] = {4, 1, 5, 9, 2, 6};
  int cmp(const void *x, const void *y)
  {
    int d = *(const int *)x - *(const int *)y;
    return desc ? -d : d;
  }
  qsort(a, 6, sizeof a[0], cmp);
  int v = 0;
  for (int i = 0; i < 6; i++)
    v = v * 10 + a[i];
  return v;
}

/* an address taken in a loop, and twice from one frame, still calls */
__attribute__((noinline)) int loop(int n)
{
  int acc = 0;
  void bump(int k) { acc += k; }
  for (int i = 1; i <= n; i++)
  {
    void (*f)(int) = bump;
    f(i);
  }
  void (*g)(int) = bump;
  g(100);
  return acc;
}

int main(void)
{
  int (*p)(void);
  printf("rec %d\n", rec(5));
  printf("keep %d\n", keep(3, &p));
  printf("sibling %d\n", sibling(20));
  printf("sorted %d %d\n", sorted(0), sorted(1));
  printf("loop %d\n", loop(4));
  return 0;
}
