/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A volatile member of a global and a volatile frame element were read once,
 * in front of the loop. */
#include <setjmp.h>
#include <stdio.h>
struct { volatile int n; } ticks;
static void tick(void) { ticks.n++; }
#define REG(a) (*(volatile unsigned *)(a))
static unsigned vt[128] __attribute__((aligned(512)));
__attribute__((noinline)) int f(void)
{
  int i = 0;
  do
  {
    i++;
  } while (ticks.n < 3 && i < 20000000);
  return i < 20000000;
}
jmp_buf jb;
volatile int cnt = 2, once, sum;
__attribute__((noinline)) void g(int k)
{
  volatile int a[2];
  a[0] = k;
  do
  {
    setjmp(jb);
    sum += a[0] * 7;
  } while (--cnt > 0);
  if (!once)
  {
    once = 1;
    a[0] = 100;
    cnt = 1;
    longjmp(jb, 1);
  }
}
int main(void)
{
  unsigned old = REG(0xE000ED08);
  for (int i = 0; i < 128; i++)
    vt[i] = ((unsigned *)old)[i];
  vt[15] = (unsigned)tick;
  REG(0xE000ED08) = (unsigned)vt;
  REG(0xE000E014) = 10000;
  REG(0xE000E018) = 0;
  REG(0xE000E010) = 7;
  int r = f();
  REG(0xE000E010) = 0;
  printf("%d\n", r);
  g(5);
  printf("%d\n", sum);
  return 0;
}
