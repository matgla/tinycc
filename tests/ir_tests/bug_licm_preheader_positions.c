/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* licm read the instruction to hoist from a stale position when an earlier
 * hoist had inserted below it, and inserted in front of a jump that an
 * `asm goto` label names. */
#include <stdio.h>
#ifdef __arm__
#define JMP "b %l[pre]"
#else
#define JMP "jmp %l[pre]"
#endif
__attribute__((noinline)) void touch(int *p) { p[1] += 0; }
__attribute__((noinline)) int f(int n, int k)
{
  int a[2] = {0, 0};
  int s = 0, i;
  touch(a);
  goto pre;
head:
  if (i >= n)
    goto done;
  {
    int t = k * 3;
    s += t;
    s += t;
  }
  goto body;
pre:
  i = 0;
  goto head;
body:
{
  int q = a[0] + 1;
  int u = k * 5;
  s += u;
  s += u;
  s += q;
  s += q;
  a[0] = i;
}
  i++;
  goto head;
done:
  return s + a[0];
}
__attribute__((noinline)) int g(int a, int b, int n, int c)
{
  int s = 0, i = 0;
  if (c)
  {
    s = 100;
    __asm__ goto(JMP : : : : pre);
  }
  s = 1;
pre:
  goto head;
back:
  if (i >= n)
    return s;
head:
  s += (a * b) ^ (a + b);
  i++;
  goto back;
}
int main(void)
{
  printf("%d %d %d\n", f(10, 3), f(0, 3), f(3, -3));
  printf("%d %d\n", g(3, 5, 4, 0), g(3, 5, 4, 1));
  return 0;
}
