/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A nested function's own name clashed with a parent static or tag of the same
 * name ("redeclaration").  Fix: the parent's sit below the body's scopes. */
#include <stdio.h>

__attribute__((noinline)) int parent(int x)
{
  static int st = 3;
  struct S
  {
    int x;
  };
  enum E
  {
    EA = 10
  };
  int b(int st)
  {
    return st + 1;
  }
  int c(void)
  {
    struct S
    {
      int y;
    };
    enum E
    {
      EB = 20
    };
    int st = 100;
    struct S s = {7};
    return s.y + EB + st;
  }
  int d(void)
  {
    struct S s = {2};
    return s.x + st;
  }
  struct S s = {1};
  return b(x) + st + c() + EA + d() + s.x;
}

int main(void)
{
  printf("%d\n", parent(4));
  return 0;
}
