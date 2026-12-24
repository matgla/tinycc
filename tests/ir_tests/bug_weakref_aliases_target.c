/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* weakref was ignored: the name became an object of its own. */
#include <stdio.h>
static int s = 1;
static int w __attribute__((weakref("s")));
static int w2 __attribute__((weakref, alias("s")));
static void fn(void) { s += 100; }
static void wf(void) __attribute__((weakref("fn")));
__attribute__((noinline)) void set(int v) { s = v; }
__attribute__((noinline)) int get(void) { return w + w2; }
int main(void)
{
  set(5);
  printf("%d\n", get());
  wf();
  printf("%d\n", get());
  return 0;
}
