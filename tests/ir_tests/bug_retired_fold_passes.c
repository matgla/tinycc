/*
 *  TCC IR - Programs three retired passes got wrong
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

/* or_bool_diamond, cmp_field_fuse and dead_var_store are gone; whatever folds
 * these shapes now must get them right. */

#include <stdio.h>

#define NI __attribute__((noinline))

/* The OR after the diamond is also reached by the computed goto. */
NI int or_by_label(int c, int sel)
{
  void *tab[2];
  int fails = 0;
  int again = 0;
  int a[2];
  a[0] = 7;
  tab[0] = &&L0;
  tab[1] = &&L1;
  if (c) a[1] = 1; else a[1] = 0;
  goto M;
L1:
  goto M;
M:
  fails |= a[1];
  if (sel == 1 && !again) { again = 1; fails = 0; goto *tab[1]; }
L0:
  return fails + a[0];
}

/* The OR reads the slot wider than the arms write it. */
union U { int i; unsigned char b[4]; };
NI int or_wider(int c)
{
  int fails = 0;
  union U u;
  u.b[1] = 1;
  u.b[2] = 0;
  u.b[3] = 0;
  if (c) u.b[0] = 1; else u.b[0] = 0;
  fails |= u.i;
  return fails;
}

/* The slot is read again through a pointer. */
NI int rd(int *p) { return p[1]; }
NI void st(int *p, int v) { p[1] = v; }
NI int or_read_again(int c)
{
  int fails = 0;
  int a[2];
  a[0] = 7;
  st(a, 0);
  if (c) a[1] = 1; else a[1] = 0;
  fails |= a[1];
  return fails + rd(a);
}

/* An assignment between two field compares. */
struct W { unsigned v; };
NI int fields(struct W p, struct W q, unsigned c)
{
  unsigned x = p.v, y = q.v, k = 100;
  if ((x & 0xff) != (y & 0xff) || (k = c & 0x3f, (x & 0xff00) != (y & 0xff00)) || x == 5)
    return k + 1000;
  return k;
}

/* The assignment's value is the address of the store. */
NI int address_assigned(int n, int *a, int *b)
{
  int *p = a;
  int **pp = 0;
  *(pp = &p) = b;
  printf("%d\n", n * 4);
  return *p;
}

int main(void)
{
  struct W a = {0x1234}, b = {0x1234}, c = {0x1334};
  int x = 1, y = 2;
  printf("%d %d\n", or_by_label(1, 1), or_by_label(0, 0));
  printf("%d %d\n", or_wider(1), or_wider(0));
  printf("%d %d\n", or_read_again(1), or_read_again(0));
  printf("%d %d\n", fields(a, b, 55), fields(a, c, 55));
  printf("%d\n", address_assigned(3, &x, &y));
  return 0;
}
