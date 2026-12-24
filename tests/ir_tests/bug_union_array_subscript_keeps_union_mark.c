/*
 *  TCC Tests - subscript of a union's array member keeps the union mark
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ir_put_lvalue_reads_pointer / _writes_nonpointer drop the pointer alias
 * class of an access when its value has union_member set, so type-based
 * disambiguation does not cross union punning.  unary_subscript carried the
 * mark through `u->ptrs[i]` only for yasc: in plain C the element lost it,
 * load_cse took the pointer read after a `long` store to the other member
 * for the earlier value, and `b` stayed `p`. */
#include <stdio.h>

union U
{
  int *ptrs[2];
  long vals[2];
};

__attribute__((noinline)) int f(union U *u, int *p)
{
  u->ptrs[1] = p;
  int *a = u->ptrs[1];
  u->vals[1] = 0;
  int *b = u->ptrs[1];
  return (a == p) + (b == NULL);
}

__attribute__((noinline)) int g(union U *u, int *p, int i)
{
  u->ptrs[i] = p;
  int *a = u->ptrs[i];
  u->vals[i] = 0;
  int *b = u->ptrs[i];
  return (a == p) + (b == NULL);
}

int main(void)
{
  int x = 7;
  union U u;
  printf("%d\n", f(&u, &x));
  printf("%d\n", g(&u, &x, 0));
  printf("%d\n", g(&u, &x, 1));
  return 0;
}
