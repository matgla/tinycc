#include <stdio.h>
volatile int g;
__attribute__((noinline)) int h(int x) { return x + 1; }
__attribute__((noinline)) int f(int n)
{ int i = 0, s = 0;
  if (i < n) { B: s += h(0); g++; ++i; if (i < 10) goto B; }
  return s; }
/* the bound is a constant the guard fails on */
__attribute__((noinline)) int f0(int k)
{ int i = 0, s = k;
  if (i > 3) { B: s += h(0); g++; ++i; if (i < 10) goto B; }
  return s; }
__attribute__((noinline)) int f1(int k)
{ int i = 0, s = k;
  if (i < 7) { B: s += h(0); g++; ++i; if (i < 10) goto B; }
  return s; }
__attribute__((noinline)) int f2(unsigned n)
{ int i = 0, s = 0;
  if ((unsigned)i != n) { B: s += h(0); g++; ++i; if (i < 6) goto B; }
  return s; }
__attribute__((noinline)) int f3(int *n)
{ int i = 0, s = 0;
  if (i < *n) { B: g++; s++; ++i; if (i < 6) goto B; }
  return s; }
int main(void)
{ int z = 0, o = 1;
  printf("%d %d\n", f(0), f(3)); printf("%d %d\n", f0(2), f1(2));
  printf("%d %d\n", f2(0), f2(5)); printf("%d %d\n", f3(&z), f3(&o)); printf("%d\n", g);
  return 0; }
