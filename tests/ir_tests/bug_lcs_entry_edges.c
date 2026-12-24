/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_const_sim took a def for the loop's entry value across edges it did not
 * see: from behind the loop, from a switch table and from an asm goto. */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(int k)
{
  int s = 0, c = 0, i;
  if (k) goto B;
  A:
  for (i = 0; i < 4; i++) s += i;
  B:
  c++;
  if (c < 3) goto A;
  return s * 100 + c;
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
#undef f
#undef main

#define g g_1
#define h h_1
#define main main_1
#define CASES case 0: return 1; case 2: return 5; case 3: return 6; case 4: return 8; case 5: return 11;
__attribute__((noinline)) static int g(int k){ int x=1;
 switch(k){ CASES case 6: x=7; case 1: while(x<100) x+=x; }
 return x; }
__attribute__((noinline)) static int h(int k){ int x=1;
 switch(k){ CASES case 6: x=7; case 1: do x+=x; while(x<100); }
 return x; }
int main(void){ int r=g(1); printf("%d\n",r); r=g(6); printf("%d\n",r); r=h(1); printf("%d\n",r); r=h(6); printf("%d\n",r); return 0; }
#undef g
#undef h
#undef main

#define g g_2
#define main main_2
__attribute__((noinline)) static int g(int k){ int x=1;
#ifdef __arm__
 __asm__ goto("cmp %0, #0\n bne %l1" : : "r"(k) : "cc" : skip);
 x=7;
#else
 if(!k) x=7; else goto skip;
#endif
 skip:
 while(x<100){ x += x; } return x; }
int main(void){ int r=g(0); printf("%d\n",r); r=g(1); printf("%d\n",r); return 0; }
#undef g
#undef main

#define f f_3
#define main main_3
__attribute__((noinline)) int f(unsigned c) {
  int x = 1, s = 0, i;
  switch (c) {
  case 0: x = 5;
  case 1:
    for (i = 0; i < 4; i++) s += x;
    return s;
  case 2: return 7;
  case 3: return 9;
  case 4: return 11;
  case 5: return 13;
  default: return -1;
  }
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
#undef f
#undef main

#define f f_4
#define main main_4
__attribute__((noinline)) int f(int c) {
  int x = 1, s = 0, i;
#ifdef __arm__
  __asm__ goto("cmp %0, #0\n\tbeq %l[L]" : : "r"(c) : "cc" : L);
#else
  if (c == 0) goto L;
#endif
  x = 5;
L:
  for (i = 0; i < 5; i++) s = (s ^ (s << 1)) + x;
  return s;
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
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
