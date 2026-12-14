/*
 * Regression test: a nested function's capture keeps its parent local's
 * CType, whose function / array type Sym lives on the parent's local stack.
 * Freed when the parent's scope closed, `sp(y)` saw a garbage function type.
 * sym_pop keeps such Syms until the parent's gen_function is done, which is
 * after compile_nested_functions.
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include <stdio.h>

static int g(int x) { return x + 1; }
static int add3(int a, int b, int c) { return a + b + c; }
static long mul(long a, short b) { return a * b; }

struct S { int a, b; };

static int f_simple(int k)
{
  int (*sp)(int) = g;
  int n(int y) { return sp(y) + k; }
  return n(4);
}

static int f_many(void)
{
  int (*p3)(int, int, int) = add3;
  long (*pm)(long, short) = mul;
  int (*arr[2])(int) = { g, g };
  int (*pa)[3];
  int data[3] = { 10, 20, 30 };
  pa = &data;
  int *ip = &data[1];
  struct S s = { 3, 4 };
  int n(int y)
  {
    return p3(y, 1, 2) + (int)pm(y, 3) + arr[1](y) + (*pa)[2] + *ip + s.a * s.b;
  }
  return n(5);
}

static int f_deep(int k)
{
  int (*sp)(int, int, int) = add3;
  int outer(int y)
  {
    int inner(int z) { return sp(z, y, k); }
    return inner(100);
  }
  return outer(10);
}

static int f_store(void)
{
  int (*sp)(int) = 0;
  void set(void) { sp = g; }
  set();
  return sp(41);
}

int main(void)
{
  printf("%d\n", f_simple(3));
  printf("%d\n", f_many());
  printf("%d\n", f_deep(1));
  printf("%d\n", f_store());
  return 0;
}
