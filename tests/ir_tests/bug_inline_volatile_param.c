/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Inline expansion bound a `volatile` parameter with the prototype's
 * unqualified type, so its accesses were plain ones and a value written before
 * longjmp was lost.  Fix: the parameter is bound with the qualifier. */
#include <setjmp.h>
#include <stdio.h>
static jmp_buf jb;
__attribute__((noinline)) static void jump(void) { longjmp(jb, 1); }

static inline int f(volatile int x, int n)
{
  if (!setjmp(jb))
  {
    for (int i = 0; i < n; i++)
      x += i;
    jump();
  }
  return x;
}

__attribute__((noinline)) int g(int a, int n) { return f(a, n) * 3; }

int main(void)
{
  printf("%d\n", g(1, 5));
  return 0;
}
