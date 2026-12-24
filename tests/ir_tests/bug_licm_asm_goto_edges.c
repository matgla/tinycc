/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:licm_field_ptr / licm_global_load saw no `asm goto` edge: a second latch
 * past the loop range, or an entry that jumps past the hoisted load. */
#include <stdio.h>
#define NI __attribute__((noinline))
#ifdef __arm__
#define JMP "b.w %l0"
#define JNZ "cmp %0, #0\n\tbne %l1"
#else
#define JMP "jmp %l0"
#define JNZ "cmpl $0, %0\n\tjne %l1"
#endif
struct S { int a; int b; };
NI int f(struct S *p, int n, int k)
{
  int s = 0, i = 0;
top:
  do
  {
    s += p->a;
    i++;
    if (i == k)
      goto other;
  } while (i < n);
  return s;
other:
  p->a = 100;
  __asm__ goto(JMP : : : : top);
  return -1;
}
NI int g(struct S *p, int n)
{
  int s = 0, i = 0;
  __asm__ goto(JMP : : : : top);
top:
  do
  {
    s += p->a;
    i++;
  } while (i < n);
  return s;
}
static int G;
static int c;
NI int lt(int a, int b) { return a < b; }
NI int h(int n)
{
  int s = 0, k = 0;
L:
  s += G;
  k++;
  if (k < n && c)
    goto L;
  G = 1;
  int r = lt(k, n);
  __asm__ goto(JNZ : : "r"(r) : "cc" : L);
  return s;
}
int H = 5;
NI int j(int n, int k)
{
  int s = 0, i = 1;
  if (k)
    __asm__ goto(JMP : : : : mid);
  i = 0;
  do
  {
    s += 2;
  mid:
    s += H;
    i++;
  } while (i < n);
  return s;
}
int main(void)
{
  struct S x = {1, 2};
  int r = f(&x, 6, 2);
  printf("%d %d\n", r, x.a);
  x.a = 7;
  printf("%d\n", g(&x, 5));
  G = 2;
  c = 0;
  printf("%d\n", h(3));
  printf("%d %d\n", j(3, 0), j(3, 1));
  return 0;
}
