/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A local declared aligned past the AAPCS 8 bytes got a slot only as aligned
 * as the frame.  It now lives at the first aligned address of a longer buffer. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) unsigned al(const void *p, unsigned a) { return (unsigned)((uintptr_t)p & (a - 1)); }

struct __attribute__((aligned(32))) line
{
  int a, b;
};

__attribute__((noinline)) int scalar(int k)
{
  _Alignas(16) int x = k;
  x += 1;
  return (int)al(&x, 16) + x;
}

__attribute__((noinline)) int array(int k)
{
  char pad = (char)k;
  __attribute__((aligned(64))) char buf[40] = "abc";
  _Alignas(16) int v[4] = {k, 2, 3, 4};
  buf[39] = pad;
  return al(buf, 64) + al(v, 16) + (int)strlen(buf) + v[0] + v[3] + buf[39] + (int)sizeof buf;
}

__attribute__((noinline)) int strukt(int k)
{
  struct line l = {k, 2};
  struct line m;
  struct line *p = &l;
  m = l;
  l.b += 10;
  return al(p, 32) + al(&m, 32) + p->a + p->b + m.b + (int)sizeof l;
}

__attribute__((noinline)) int self(void)
{
  struct __attribute__((aligned(16))) s
  {
    void *me;
  } s = {&s};
  return s.me == &s && !al(&s, 16);
}

__attribute__((noinline)) int in_loop(int n)
{
  int sum = 0;
  for (int i = 0; i < n; i++)
  {
    switch (i & 1)
    {
      _Alignas(16) volatile int y;
    case 0:
      y = i;
      sum += y + al((const void *)&y, 16);
      break;
    case 1:
      y = 2 * i;
      sum += y + al((const void *)&y, 16);
      break;
    }
  }
  return sum;
}

__attribute__((noinline)) int nested(int k)
{
  _Alignas(16) int x[2] = {k, k + 1};
  int inner(int d)
  {
    x[1] += d;
    return x[0] + x[1] + al(x, 16);
  }
  return inner(5) + x[1];
}

static int cleaned;
static void done(int *p) { cleaned = *p + (int)al(p, 16); }

__attribute__((noinline)) void cleanup(int k)
{
  __attribute__((cleanup(done), aligned(16))) int x = k;
  x++;
}

int main(void)
{
  printf("%d\n", scalar(2));
  printf("%d\n", array(5));
  printf("%d\n", strukt(7));
  printf("%d\n", self());
  printf("%d\n", in_loop(6));
  printf("%d\n", nested(3));
  cleanup(8);
  printf("%d\n", cleaned);
  return 0;
}
