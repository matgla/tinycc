/*
 *  TCC IR - nested functions naming more than 32 parent names
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* frontend/gen/nested: the capture and parent-name tables of NestedFunc were
 * fixed at 32 and dropped the rest silently ('v32' undeclared).  They grow
 * now: locals, statics, typedefs, enum constants, tags and grandparent
 * captures past 32, plus a write through a capture and exactly 32. */
#include <stdio.h>

#define L40(X)                                                                                                      \
  X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15) X(16) X(17) X(18) X(19)   \
  X(20) X(21) X(22) X(23) X(24) X(25) X(26) X(27) X(28) X(29) X(30) X(31) X(32) X(33) X(34) X(35) X(36) X(37)     \
  X(38) X(39)
#define L32(X)                                                                                                      \
  X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15) X(16) X(17) X(18) X(19)   \
  X(20) X(21) X(22) X(23) X(24) X(25) X(26) X(27) X(28) X(29) X(30) X(31)

static int locals40(int base)
{
#define DECL(n) int v##n = base + n * 3;
  L40(DECL)
#undef DECL
  int sum(void)
  {
    int s = 0;
#define ADD(n) s += v##n;
    L40(ADD)
#undef ADD
    return s;
  }
  void bump(void)
  {
    v39 += 1000;
    v0 += 7;
  }
  bump();
  return sum() + v39;
}

static int locals32(void)
{
#define DECL(n) int w##n = n;
  L32(DECL)
#undef DECL
  int sum(void)
  {
    int s = 0;
#define ADD(n) s += w##n;
    L32(ADD)
#undef ADD
    return s;
  }
  return sum();
}

static int statics40(void)
{
#define DECL(n) static int s##n = n * 2;
  L40(DECL)
#undef DECL
  int sum(void)
  {
    int r = 0;
#define ADD(n) r += s##n;
    L40(ADD)
#undef ADD
    s39++;
    return r;
  }
  int a = sum();
  return a + sum();
}

static int typedefs40(void)
{
#define DECL(n) typedef char t##n[n + 1];
  L40(DECL)
#undef DECL
  int sum(void)
  {
    int r = 0;
#define ADD(n) r += (int)sizeof(t##n);
    L40(ADD)
#undef ADD
    return r;
  }
  return sum();
}

static int enums40(void)
{
#define DECL(n) e##n = n * 5,
  enum { L40(DECL) eend };
#undef DECL
  int sum(void)
  {
    int r = 0;
#define ADD(n) r += e##n;
    L40(ADD)
#undef ADD
    return r + eend;
  }
  return sum();
}

static int tags40(void)
{
#define DECL(n) struct g##n { char c[n + 1]; };
  L40(DECL)
#undef DECL
  int sum(void)
  {
    int r = 0;
#define ADD(n) r += (int)sizeof(struct g##n);
    L40(ADD)
#undef ADD
    return r;
  }
  return sum();
}

static int grandparent40(int base)
{
#define DECL(n) int u##n = base - n;
  L40(DECL)
#undef DECL
  int mid(int k)
  {
    int inner(void)
    {
      int s = 0;
#define ADD(n) s += u##n;
      L40(ADD)
#undef ADD
      u20 = -1;
      return s;
    }
    return inner() * k;
  }
  int r = mid(2);
  return r + u20;
}

int main(void)
{
  printf("locals40 %d\n", locals40(1));
  printf("locals32 %d\n", locals32());
  printf("statics40 %d\n", statics40());
  printf("typedefs40 %d\n", typedefs40());
  printf("enums40 %d\n", enums40());
  printf("tags40 %d\n", tags40());
  printf("grandparent40 %d\n", grandparent40(100));
  return 0;
}
