/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

/* A nested function used as a cleanup handler gets the static chain
 * (cleanup.c try_call_scope_cleanup shares call.c's SET_CHAIN and
 * nb_real_calls), at its own level: child, sibling, and via goto. */

#include <stdio.h>

int acc;

__attribute__((noinline)) int cleanup_param(int a)
{
  void done(int *p) { acc += *p * 10 + a; }
  {
    int x __attribute__((cleanup(done))) = 4;
    x++;
  }
  return acc;
}

__attribute__((noinline)) int cleanup_write(int a)
{
  int acc2 = 0;
  void done(int *p) { acc2 += *p; }
  {
    int x __attribute__((cleanup(done))) = 4;
  }
  return acc2 + a;
}

/* Small enough to inline at its direct call: the cleanup call still counts. */
__attribute__((noinline)) int cleanup_also_inlined(int a)
{
  int sum = 0;
  void add(int *p) { sum += *p + a; }
  int one = 1;
  add(&one);
  {
    int y __attribute__((cleanup(add))) = 100;
  }
  return sum;
}

/* The cleanup handler is a sibling of the nested function that runs it. */
__attribute__((noinline)) int cleanup_sibling(int a)
{
  int total = 0;
  void done(int *p) { total += *p * a; }
  void user(int v)
  {
    int z __attribute__((cleanup(done))) = v;
    total += 1;
  }
  user(3);
  user(5);
  return total;
}

/* The handler belongs to the outer function, run from a grandchild. */
__attribute__((noinline)) int cleanup_ancestor(int a)
{
  int total = 0;
  void done(int *p) { total += *p + a; }
  void mid(int v)
  {
    void inner(int w)
    {
      int z __attribute__((cleanup(done))) = w;
    }
    inner(v * 2);
  }
  mid(7);
  return total;
}

/* Leaving the scope by goto runs the cleanup with the chain too. */
__attribute__((noinline)) int cleanup_goto(int a, int n)
{
  int hits = 0;
  void done(int *p) { hits += *p + a; }
  for (int i = 0; i < n; i++)
  {
    int z __attribute__((cleanup(done))) = i;
    if (i == 2)
      goto out;
  }
out:
  return hits;
}

/* An ordinary (file-scope) cleanup is unchanged. */
static int plain_hits;
static void plain_done(int *p) { plain_hits += *p; }
__attribute__((noinline)) int cleanup_plain(int v)
{
  {
    int z __attribute__((cleanup(plain_done))) = v;
  }
  return plain_hits;
}

int main(void)
{
  printf("%d %d\n", cleanup_param(2), cleanup_write(0));
  printf("%d\n", cleanup_also_inlined(3));
  printf("%d\n", cleanup_sibling(10));
  printf("%d\n", cleanup_ancestor(1));
  printf("%d\n", cleanup_goto(100, 5));
  printf("%d\n", cleanup_plain(9));
  return 0;
}
