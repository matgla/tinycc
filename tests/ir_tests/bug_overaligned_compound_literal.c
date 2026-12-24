/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A block-scope compound literal of a type aligned past 8 bytes sat in an
 * ordinary frame slot (decl_initializer_alloc places only named objects at run
 * time).  It is copied into an aligned one. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct __attribute__((aligned(32))) L { int a, b; };
typedef int AI __attribute__((aligned(64)));
typedef float V4 __attribute__((vector_size(16)));
struct plain { int a, b; };
#define NI __attribute__((noinline))

NI unsigned off(const void *p, unsigned a) { return (unsigned)((uintptr_t)p & (a - 1)); }
NI int sum(const struct L *p, int n) { int s = 0; while (n--) s = s * 10 + p[n].a + p[n].b; return s; }
NI int byval(struct L l) { return l.a * 100 + l.b; }

NI int at_depth(int depth, int x)
{
  char pad[8 * depth + 4];
  memset(pad, x, sizeof pad);
  struct L *p = &(struct L){x, x + 1};
  p->a += pad[1];
  return (int)off(p, 32) * 1000 + sum(p, 1);
}

int main(void)
{
  int k = 3;
  printf("%u %u %u\n", off(&(struct L){1}, 32), off(&(AI){k}, 64), off(&(V4){1, 2, 3, 4}, 16));
  struct L *arr = (struct L[]){{1, 2}, {k, 4}, {5, k + 3}};
  printf("%u %d %d\n", off(arr, 32), sum(arr, 3), (int)(sizeof((struct L[]){{1}, {2}}) / sizeof(struct L)));
  for (int d = 0; d < 4; d++)
    printf("%d ", at_depth(d, d));
  printf("\n%d %d\n", byval((struct L){k, 7}), ((struct L){k, 9}).b);
  struct L *w = &(struct L){.b = 8};
  w->a = 5;
  printf("%d %d %d\n", w->a, w->b, (&(struct plain){4, k})->b);
  for (int i = 0; i < 2; i++)
  {
    struct L *q = &(struct L){i, i};
    q->a++;
    printf("%d%d ", q->a, q->b);
  }
  printf("\n");
  return 0;
}
