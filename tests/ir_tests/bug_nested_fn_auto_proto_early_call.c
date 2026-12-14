/*
 *  TCC Tests - a nested function used before its definition through `auto`
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A block-scope `auto` prototype was declared as an extern: a call or an
 * address taken before the nested definition bound the global name with no
 * static chain.  The prototype now makes the nested function's Sym and the
 * definition in that block adopts it. */
#include <stdio.h>

#define NI __attribute__((noinline))

/* a global of the same name the parent must not call */
NI int later(int v) { return v + 9000; }
NI int g(int v) { return v + 500; }

NI int call(int (*fn)(int), int x) { return fn(x); }

/* the reproducer: a call before and after the definition */
NI int p(int x)
{
  auto int later(int);
  int r = later(2);
  int later(int v) { return v + x; }
  return r * 100 + later(x);
}

/* the address before the definition: a trampoline */
NI int addr(int x)
{
  auto int later(int);
  int (*fp)(int) = later;
  int r = call(fp, 1);
  int later(int v) { return v * 10 + x; }
  return r + fp(2) * 1000;
}

/* in an inner block, the parent's capture written before the call */
NI int inner(int x)
{
  int r = 0;
  {
    auto int later(int);
    x += 3;
    r += later(1);
    int later(int v) { return v + x; }
  }
  return r * 100 + later(0) / 1000;
}

/* mutual recursion: a sibling defined between the prototype and the
 * definition, and the parent calling both before either definition */
NI int mutual(int k)
{
  auto int odd(int);
  auto int even(int);
  int r = even(4) * 10 + odd(4);
  int even(int n) { return n ? odd(n - 1) : 1 + k; }
  int odd(int n) { return n ? even(n - 1) : 0 + k; }
  return r * 100 + even(3) * 10 + odd(3);
}

/* inside a nested function: the chain is the enclosing nested frame */
NI int deep(int x)
{
  NI int outer(int y)
  {
    auto int in(int);
    int r = in(y);
    int in(int v) { return v + x * 10 + y; }
    return r * 1000 + in(0);
  }
  return outer(3);
}

/* a plain block-scope prototype still names the global */
NI int plain(int x)
{
  int g(int);
  return g(x);
}

int main(void)
{
  printf("p %d\n", p(6));
  printf("addr %d\n", addr(4));
  printf("inner %d\n", inner(5));
  printf("mutual %d\n", mutual(2));
  printf("deep %d\n", deep(4));
  printf("plain %d\n", plain(1));
  return 0;
}
