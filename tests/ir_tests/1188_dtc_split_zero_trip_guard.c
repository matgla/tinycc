#include <stdio.h>
__attribute__((noinline)) unsigned f(unsigned n)
{ unsigned r = 0;
  if (n < 4) goto zero;
body:
  r += 3; n -= 4;
  if (n >= 4) goto body;
  return r;
zero:
  return n + r; }
volatile int sink;
__attribute__((noinline)) unsigned g(unsigned n, unsigned q)
{ unsigned r = q;
  if (n < 4) goto zero;
body:
  r = r * 3 + 1; sink++; n -= 4;
  if (n >= 4) goto body;
  sink = r;
  return r;
zero:
  sink = 7;
  return n * 100 + q; }
__attribute__((noinline)) int h(int n, int *p)
{ if (n < 5) goto zero;
body:
  *p += 2; n -= 5;
  if (n >= 5) goto body;
  return *p;
zero:
  *p = n;
  return -n; }
int main(void)
{ int v = 1, w = 1;
  printf("%u %u\n", f(3), f(10));
  printf("%u %u\n", g(3, 9), g(10, 9));
  printf("%d %d", h(4, &v), h(17, &w)); printf(" %d %d\n", v, w);
  return 0; }
