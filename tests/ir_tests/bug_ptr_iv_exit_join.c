/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ptr_iv_exit_subst (and loop_const_sim): the exit block must be reached by the
 * counted exit alone, and a user's `if (i > 3) goto after;` is no zero-trip
 * guard to delete. */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(int k) {
  int a[32]; int *p = a + 1; int i = 0;
  if (k) goto out;
  p = a;
  do { p++; i++; } while (i < 10);
out:
  return (int)(p - a);
}
int main(void) { printf("%d\n", f(1)); printf("%d\n", f(0)); return 0; }
#undef f
#undef main

#define main main_1
#define run run_1
__attribute__((noinline)) int run(int k) {
  int buf[20]; int i; int r = 0;
  int *V = buf;
  i = 5;
  if (i > 3) goto after;
  while (i < 10) { buf[i] = k; i++; V++; }
after:
  r += (int)(V - buf) * 10;
  r += i;
  return r;
}
int main(void) { printf("%d\n", run(7)); return 0; }
#undef main
#undef run

#define S S_2
#define main main_2
#define run run_2
#define s s_2
struct S { int buf[8]; };
static struct S s;
__attribute__((noinline)) int run(void) {
  int i; int *V = s.buf;
  i = 5;
  if (i > 3) goto after;
  while (i < 10) { i++; V++; }
after:
  return (int)(V - s.buf);
}
int main(void) { printf("%d\n", run()); return 0; }
#undef S
#undef main
#undef run
#undef s

int main(void) {
  main_0();
  main_1();
  main_2();
  return 0;
}
