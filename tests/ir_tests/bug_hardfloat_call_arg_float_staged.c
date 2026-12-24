/*
 *  TCC IR - hard-float call argument staged through a core register
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* -mfloat-abi=hard: a float or double argument held in core registers (a call
 * result moved off s0/d0, or an address) was copied to its VFP register after
 * the core argument moves had overwritten them. */
#include <stdio.h>

static unsigned bits(float f)
{
  union
  {
    float f;
    unsigned u;
  } x;
  x.f = f;
  return x.u;
}

static void check(const char *w, float got, unsigned a, unsigned b, int want)
{
  unsigned e = want ? a : b;
  printf("%s: 0x%08x %s\n", w, bits(got), bits(got) == e ? "ok" : "BAD");
}

static void check2(float x, int i, float y, unsigned j, unsigned ex, unsigned ey)
{
  printf("two: %d %u %s %s\n", i, j, bits(x) == ex ? "ok" : "BAD", bits(y) == ey ? "ok" : "BAD");
}

volatile float v = 0.0f;
volatile float w = 1.5f;

__attribute__((noinline)) float id(float a)
{
  return a;
}

__attribute__((noinline)) const float *ptr(void)
{
  return (const float *)&w;
}

struct S
{
  int a, b, c;
};

__attribute__((noinline)) int arg(int n)
{
  return n;
}

__attribute__((noinline)) double dbl(double d)
{
  return d;
}

__attribute__((noinline)) int ks(struct S s, int c, double f)
{
  return s.a + s.b + s.c + c + (int)(f * 2);
}

__attribute__((noinline)) int kd(int a, double f, int b, float g)
{
  return a + b + (int)(f * 4) + (int)(g * 2);
}

volatile double vd = 3.25;

__attribute__((noinline)) const double *dptr(void)
{
  return (const double *)&vd;
}

int main(void)
{
  struct S s = {1, 2, 3};
  printf("struct+double: %d\n", ks(s, arg(-1), dbl(1.5)));
  printf("int+double+float: %d\n", kd(arg(1), dbl(2.5), arg(2), id(w)));
  printf("double deref: %d\n", kd(arg(1), *dptr(), arg(2), 0.5f));
  check("zero", id(v), 0x32800000u, 0, 0);
  check("one5", id(w), 0x12345678u, 0x3fc00000u, 0);
  check2(id(w), 7, id(v), 9u, 0x3fc00000u, 0);
  check("deref", *ptr(), 0x12345678u, 0x3fc00000u, 0);
  check("plain", w, 0, 0x3fc00000u, 0);
  return 0;
}
