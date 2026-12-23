/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* pure_call_cse reused a result although the argument changed: a parameter
 * written before the first call or on a back edge, a barrel-shifted operand,
 * a direct write to an address-taken variable. */
#include <stdio.h>
#include <stdio.h>

#define main main_0
#define pure_id pure_id_0
#define test_pcse_addrtaken_add test_pcse_addrtaken_add_0

__attribute__((noinline, pure))
int pure_id(int x) {
    return x * 3 + 1;
}

__attribute__((noinline))
int test_pcse_addrtaken_add(int p, int v) {
    int *q = &p;
    int a = p + 1;
    *q = v;
    int r1 = pure_id(a);
    int b = p + 1;
    int r2 = pure_id(b);
    return r1 + r2;
}

int main(void) {
    printf("%d\n", test_pcse_addrtaken_add(1, 50));
    return 0;
}
#undef main
#undef pure_id
#undef test_pcse_addrtaken_add

#define main main_1
#define sq sq_1
#define u u_1
__attribute__((noinline)) static int sq(int a){return a*a+1;}
__attribute__((noinline)) static int u(int a,int b){int p=a-(b>>1); int q=a-b; int r=sq(p)*100; r+=sq(q); return r;}
int main(void){printf("%d\n",u(9,6));return 0;}
#undef main
#undef sq
#undef u

#define main main_2
#define seti seti_2
#define sq sq_2
#define t t_2

__attribute__((noinline)) static void seti(int *p, int v) { *p = v; }
__attribute__((noinline)) static int sq(int a) { return a * a + 1; }

__attribute__((noinline)) static int t(int k)
{
  int x = k;
  seti(&x, x * 3);
  int r = sq(x);
  x = x + k;
  r += sq(x);
  return r;
}
int main(void)
{
  printf("%d %d\n", t(7), t(-3));
  return 0;
}
#undef main
#undef seti
#undef sq
#undef t

#define f f_3
#define loadp loadp_3
#define main main_3
__attribute__((pure,noinline)) int loadp(int *p) { return *p; }
__attribute__((noinline)) int f(int n) {
  int *p = &n;
  int a = loadp(p);
  int b = n++;
  int c = n;
  int d = loadp(p);
  int e = *p;
  return a * 100000 + b * 10000 + c * 1000 + d * 100 + e;
}
int main(void) {
  int i;
  for (i = 0; i < 6; i++)
    printf("%d\n", f(i));
  return 0;
}
#undef f
#undef loadp
#undef main

#define main main_4
#define sq sq_4
#define w w_4
__attribute__((noinline)) static int sq(int a){return a*a+1;}
__attribute__((noinline)) static int w(int a,int n){int s=0; int t0=a+1; for(int i=0;i<n;i++){ s+=sq(t0)*100+sq(a+1); a+=2;} return s;}
int main(void){printf("%d\n",w(2,4));return 0;}
#undef main
#undef sq
#undef w

#define f f_5
#define loadp loadp_5
#define main main_5
__attribute__((pure,noinline)) int loadp(int *p) { return *p; }
__attribute__((noinline)) int f(int n) {
  int *p = &n;
  int a = loadp(p);
  int b = n++;
  int c = n;
  int d = loadp(p);
  int e = *p;
  return a * 100000 + b * 10000 + c * 1000 + d * 100 + e;
}
int main(void) {
  int i;
  for (i = 0; i < 6; i++)
    printf("%d\n", f(i));
  return 0;
}
#undef f
#undef loadp
#undef main

int main(void) {
  main_0();
  main_1();
  main_2();
  main_3();
  main_4();
  main_5();
  return 0;
}
