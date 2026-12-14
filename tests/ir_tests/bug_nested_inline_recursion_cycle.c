/*
 *  TCC IR - nested functions calling each other in a cycle are not inlined forever
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

/* unary_funcall_body let a nested callee past the inliner's depth cap and
 * cycle check, so l2 -> l1 -> l2 expanded until the compile was killed
 * (-O2/-Os).  Fix: nested callees obey both like any other callee. */
#include <stdio.h>
#define NI __attribute__((noinline))

NI int multi(int a)
{
  int l1(int y)
  {
    int l2(int z) { return z + (y > 0 ? l1(y - 1) : 0); }
    return l2(y * 10);
  }
  return l1(2) + a;
}

/* a self-recursive nested function */
NI int fact(int n)
{
  int base = 1;
  int f(int k) { return k <= 1 ? base : k * f(k - 1); }
  return f(n);
}

/* a recursive nested function that reads a captured aggregate */
NI int sum_arr(int n)
{
  int arr[5] = {1, 2, 3, 4, 5};
  struct { int bias; } s = {100};
  int rec(int i) { return i < 0 ? s.bias : arr[i] + rec(i - 1); }
  return rec(n - 1);
}

/* three nested functions in a cycle */
NI int tri(int n)
{
  int acc = 0;
  auto int a(int k);
  int c(int k) { acc += 3; return k > 0 ? a(k - 1) : acc; }
  int b(int k) { acc += 2; return c(k); }
  int a(int k) { acc += 1; return b(k); }
  return a(n);
}

/* a non-recursive chain still works (and may inline) */
NI int chain(int x)
{
  int m = 3;
  int g(int v) { return v * m; }
  int h(int v) { return g(v) + g(v + 1); }
  return h(x);
}

int main(void)
{
  printf("multi %d\n", multi(1));
  printf("fact %d\n", fact(6));
  printf("sum_arr %d\n", sum_arr(5));
  printf("tri %d\n", tri(3));
  printf("chain %d\n", chain(4));
  return 0;
}
