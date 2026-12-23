/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* canonicalize_zig_counter rewrote loops whose counter or copies are written
 * or read behind its back: pointers, nested functions, a jump to the header,
 * a read placed before the loop. */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(int n)
{
  int B, A;
  int s = 0;
  __attribute__((noinline)) int get(void) { return B; }
  B = 0;
loop:
  A = B;
  if (!(A < 1000))
    goto out;
  s += get() * n;
  A = A + 1;
  B = A;
  goto loop;
out:
  return s;
}
int main(void) { printf("%d\n", f(1)); return 0; }
#undef f
#undef main

#define f f_1
#define gq gq_1
#define main main_1
#define use use_1
int sum, cnt;
int *gq;
void __attribute__((noinline)) use(int v) { sum += v; cnt++; }
void __attribute__((noinline)) f(int *out)
{
  int a, b;
  gq = &a;
  b = 0;
  *out = 7;
  while (1) {
    a = b;
    if (!(a < 10)) break;
    use(a);
    if (cnt > 6) break;
    if (a == 3) { *gq = 10; continue; }
    a = a + 1;
    b = a;
  }
}
int main(void) { int out[1]; f(out); printf("%d %d %d\n", out[0], sum, cnt); return 0; }
#undef f
#undef gq
#undef main
#undef use

#define f f_2
#define gp gp_2
#define main main_2
#define reg reg_2
#define sum sum_2
#define use use_2
int sum;
int *gp;
void __attribute__((noinline)) reg(int *p) { gp = p; }
void __attribute__((noinline)) use(int v) { sum += v; }
void __attribute__((noinline)) f(int *out)
{
  int a, b;
  reg(&a);
  b = 0;
  *gp = 100;
  *out = 7;
  while (1) {
    a = b;
    if (!(a < 10)) break;
    use(a);
    a = a + 1;
    b = a;
  }
}
int main(void) { int out[1]; f(out); printf("%d %d\n", out[0], sum); return 0; }
#undef f
#undef gp
#undef main
#undef reg
#undef sum
#undef use

#define f f_3
#define main main_3
__attribute__((noinline)) int f(int n)
{
  int B, A;
  int s = 0, round = 0;
top:
  if (round)
  {
    A = n;
    s = (s % 10000) * 10 + A;
    goto loop;
  }
  s = s + 1;
  B = 0;
loop:
  A = B;
  if (!(A < 1000))
    goto out;
  s = (s % 10000) * 10 + A;
  A = A + 1;
  B = A;
  goto loop;
out:
  if (++round < 2)
    goto top;
  return s;
}
int main(void) { printf("%d\n", f(2)); return 0; }
#undef f
#undef main

#define f f_4
#define main main_4
__attribute__((noinline)) int f(int m)
{
  int B, A, C = 0;
  int s = 0, o;
  for (o = 0; o < m; o++)
  {
    s = s * 31 + C;
    B = 0;
  loop:
    A = B;
    C = A;
    if (!(C < 1000))
      goto out;
    s += A;
    A = A + 1;
    B = A;
    goto loop;
  out:;
  }
  return s;
}
int main(void) { printf("%d\n", f(3)); return 0; }
#undef f
#undef main

int main(void) {
  main_0();
  main_1();
  main_2();
  main_3();
  main_4();
  return 0;
}
