/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* SETIF folds and fusions across a barrel shift, a captured parameter, joins
 * not flagged yet, and a 64-bit EQ whose consumer moved away from the CMP. */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(int a, int b) {
  int t = (a < b) | ((a > b) << 1);
  return t != 1;
}
int main(void) { printf("%d %d %d\n", f(1, 5), f(5, 1), f(3, 3)); return 0; }
#undef f
#undef main

#define g g_1
#define main main_1
__attribute__((noinline)) int g(int a,int b,int c){ int t=(a<b); if(c) t=(a==b); return -t; }
int main(void){
 printf("%d %d %d %d\n",g(1,2,0),g(2,1,0),g(2,2,1),g(1,2,1));
 printf("%d %d %d %d\n",g(3,3,0),g(3,4,1),g(0,0,0),g(0,5,1));
 return 0;}
#undef g
#undef main

#define f f_2
#define main main_2
__attribute__((noinline)) int f(int a, int b, int sel, int init)
{
  int r = 0;
  signed char t = init;
  switch (sel) {
  case 0:
    t = a < b;
  case 1:
    if (t) r += 1; else r += 2;
    break;
  case 2: r = 5; break;
  case 3: r = 6; break;
  case 4: r = 7; break;
  }
  t = a == b;
  if (t) r += 10; else r += 20;
  return r;
}
int main(void)
{
  for (int i = 0; i < 40; i++) {
    int x = f(i & 1, (i >> 1) & 1, (i >> 2) % 5, i & 1);
    printf("%d %d\n", i, x);
  }
  return 0;
}
#undef f
#undef main

#define f f_3
#define main main_3
__attribute__((noinline)) int f(int a, int b, int sel, int init)
{
  int r = 0;
  signed char t = init;
  void *p = sel ? &&test : &&def;
  goto *p;
def:
  t = a < b;
test:
  if (t) r += 1; else r += 2;
  t = a == b;
  if (t) r += 10; else r += 20;
  return r;
}
int main(void)
{
  for (int i = 0; i < 16; i++) {
    int x = f(i & 1, (i >> 1) & 1, (i >> 2) & 1, i >> 3);
    printf("%d %d\n", i, x);
  }
  return 0;
}
#undef f
#undef main

#define f f_4
#define g g_4
#define main main_4
#define say say_4
#define yell yell_4
__attribute__((noinline)) void say(int v) { printf("say %d\n", v); }
__attribute__((noinline)) void yell(int v) { printf("yell %d\n", v); }
__attribute__((noinline)) void f(long long a, long long b, int *p)
{
  int t = a == b;
  *p = 7;
  if (t) { say(1); say(2); } else { yell(3); say(4); yell(5); }
}
__attribute__((noinline)) void g(unsigned long long a, unsigned long long b, int *p)
{
  int t = a != b;
  *p = 8;
  if (t) { say(6); say(7); } else { yell(8); say(9); yell(10); }
}
int main(void)
{
  int r = 0;
  f(1, 2, &r); f(2, 2, &r); f(0x100000001LL, 0x100000002LL, &r);
  g(1, 2, &r); g(2, 2, &r); g(5, 3, &r);
  printf("%d\n", r);
  return 0;
}
#undef f
#undef g
#undef main
#undef say
#undef yell

#define f f_5
#define main main_5
__attribute__((noinline)) int f(int a, int b)
{
  void g(void) { a += 10; }
  int t = a < b;
  g();
  return (t == 0) * 100 + a;
}
/* f(i, 3) for i = -12, -9, ... 9 */

int main(void) { for (int i = -12; i <= 9; i += 3) printf("%d ", f(i, 3)); printf("\n"); return 0; }
#undef f
#undef main

#define g3 g3_6
#define main main_6
__attribute__((noinline)) int g3(unsigned a,unsigned b,int c){
  int r; if(c) r=a<b; else r=(a>b); int t=r; if(t) return (int)a; return (int)b+t; }

int main(void) { printf("%d %d %d %d\n", g3(0,3,3), g3(3,0,0), g3(5,5,1), g3(0,3,0)); return 0; }
#undef g3
#undef main

int main(void) {
  main_0();
  main_1();
  main_2();
  main_3();
  main_4();
  main_5();
  main_6();
  return 0;
}
