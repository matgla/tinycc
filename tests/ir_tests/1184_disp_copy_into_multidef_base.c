#include <stdio.h>
struct S { int a, b, c, d; };
static struct S s1 = {1, 2, 3, 4}, s2 = {5, 6, 7, 8};
__attribute__((noinline)) struct S *fp(int v) { return v ? &s1 : &s2; }
__attribute__((noinline)) void h2(int c, int a, int b, int v) { (c ? fp(a) : fp(b))->b = v; }
__attribute__((noinline)) int h3(int c, int a, int b) { return (c ? fp(a) : fp(b))->c; }
__attribute__((noinline)) int f(int c, int *p, int *q) { return *((c ? p + 2 : q + 3) + 1); }
__attribute__((noinline)) void st(int c, int *p, int *q) { *((c ? p + 2 : q + 3) + 1) = 99; }
__attribute__((noinline)) int n3(int c, short *p, short *q, short *r) { return *((c ? (c > 1 ? p + 4 : q + 5) : r + 6) - 1); }
int main(void)
{ int a[8] = {0, 1, 2, 3, 4, 5, 6, 7}, b[8] = {10, 11, 12, 13, 14, 15, 16, 17};
  short x[8] = {0, 1, 2, 3, 4, 5, 6, 7}, y[8] = {20, 21, 22, 23, 24, 25, 26, 27}, z[8] = {30, 31, 32, 33, 34, 35, 36, 37};
  h2(1, 1, 0, 9); h2(0, 1, 0, 8); printf("%d %d\n", s1.b, s2.b);
  printf("%d %d %d %d\n", h3(1, 1, 0), h3(0, 1, 0), h3(1, 0, 1), h3(0, 0, 1));
  printf("%d %d\n", f(1, a, b), f(0, a, b)); st(1, a, b); st(0, a, b); printf("%d %d\n", a[3], b[4]);
  printf("%d %d %d\n", n3(2, x, y, z), n3(1, x, y, z), n3(0, x, y, z));
  return 0; }
