/*
 *  TCC Tests - ADD #imm -> LOAD/STORE_INDEXED fusion over a rewritten base
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:target_gens folded `t = p + #4; *t` into `[p, #4]`, which reads p at the
 * access instead of at the ADD.  A reassigned parameter keeps its name (a second
 * def), and an address-taken one changes through a store to its home, so the
 * fused access went to the new p.  arm_extract_add_imm_base now asks
 * arm_indexed_operands_hold, as the SHL+ADD fusions do, and that helper takes a
 * never-written PARAM as stable across blocks.  The ordinary cases at the end
 * must still fuse and stay right. */
#include <stdio.h>

__attribute__((noinline)) void st_reassigned(int *p, int *other)
{
  int *q = p + 1;
  p = other;
  *q = 1;
  p[1] = 2;
}

__attribute__((noinline)) int ld_reassigned(int *p, int *other)
{
  int *q = p + 1;
  p = other;
  int v = *q;
  return v * 100 + p[0];
}

__attribute__((noinline)) int st_addrtaken(int *p, int *z)
{
  int **q = &p;
  int *r = p + 2;
  *q = z;
  *r = 77;
  return *p;
}

__attribute__((noinline)) int ld_addrtaken(int *p, int *z)
{
  int **q = &p;
  int *r = p + 1;
  *q = z;
  return *r * 10 + *p;
}

__attribute__((noinline)) int ld_loop(int *p, int *o, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
  {
    int *q = p + 1;
    p = o + i;
    s = s * 10 + *q;
  }
  return s;
}

/* Must keep fusing: the base is not rewritten between the ADD and the access. */
__attribute__((noinline)) void st_plain(int *p, int a, int b)
{
  p[1] = a;
  p[2] = b;
}

__attribute__((noinline)) int ld_after_rewrite(int *p, int *other)
{
  p = other;
  int *q = p + 1;
  return *q + p[2];
}

int main(void)
{
  int a[2] = {10, 20}, b[2] = {30, 40};
  st_reassigned(a, b);
  printf("%d %d %d %d\n", a[0], a[1], b[0], b[1]);

  int c[2] = {10, 20}, d[2] = {30, 40};
  printf("%d\n", ld_reassigned(c, d));

  int m[12] = {0};
  int r = st_addrtaken(m, m + 9);
  printf("%d %d %d\n", r, m[2], m[11]);

  int e[2] = {1, 2}, f[2] = {3, 4};
  printf("%d\n", ld_addrtaken(e, f));

  int o[5] = {1, 2, 3, 4, 5}, s[2] = {9, 8};
  printf("%d\n", ld_loop(s, o, 4));

  int k[3] = {0, 0, 0};
  st_plain(k, 11, 12);
  printf("%d %d %d\n", k[0], k[1], k[2]);

  int x[3] = {1, 2, 3}, y[3] = {4, 5, 6};
  printf("%d\n", ld_after_rewrite(x, y));
  return 0;
}
