/* docs/bugs: static-init-anon-symbol-address-vs-contents-confused,
 * static-init-complex-long-long-writes-frame-offset; and at -O1 an unsized
 * array initialized by a compound literal lost every later global */
#include <stdio.h>
#include <stdint.h>
int x = 7;
struct P { int a, b; };
struct S { int a[2]; long long v; int bf : 5; char *p; };
static struct S s = { {1,2}, (int){5}, (int){9}, (char *){"zz"} };
static int arr[] = (int[]){3,4,5};
static struct P arr2[2] = { (struct P){5,6} };
static int *pa = (int[]){8,9};
static char *q = (char *){"abc"};
static int *r = (int *){&x};
static char *str = "lit";
static char (*ps)[4] = &"abc";
static uintptr_t t[2] = { (uintptr_t)&(int){5}, (uintptr_t)"hello" };
static uintptr_t u = (uintptr_t)"hello";
static float f = (float){1.5f};
static char ca[] = (char[]){"xy"};
static struct P pp = (struct P){1, 2};
static struct P *ppp = &(struct P){3, 4};
static _Bool bo = 1;
static int after;
static _Complex double z = 3;
static _Complex float zf = 4;
static _Complex short zs = 70000 - 69999;
static _Complex long long zl = 5;
static _Complex long long zl2 = 0x100000005LL;
static _Complex long long zl3 = 5 + 7i;
static _Complex long long zl4 = -5 - 7i;
static _Complex long long zl5 = 2.5 + 3.5i;
static _Complex long long zl6 = 9LL * 1i;
static _Complex long long zl7 = (_Complex long long)-2;
static _Complex long long zl8 = (_Complex unsigned long long)(_Complex long long)-2;
static _Complex int zi = (_Complex long long)(11 + 12i);
static long long zr = __real__ (_Complex long long)13;
static double zd = (double)(_Complex long long)14;
static _Complex double zdl = (_Complex long long)(15 + 16i);
static _Complex long long arrz[2] = { 1, -1 };
static _Complex long long f1 = 5LL + 7i;
static _Complex long long f3 = (5LL + 7i) * (2 - 3i) - 1;
static _Complex long long f4 = -(5LL + 7i);
struct C { char c; _Complex long long z; int tail; } sc = { 1, 21 + 22i, 3 };
#define ZL(z) printf("%lld %lld; ", __real__ (z), __imag__ (z))
int main(void) {
  static _Complex long long loc = 31 + 32i;
  _Complex long long au = 41;
  _Complex long long *pz = &(_Complex long long){ 51 };
  printf("%d %d %lld %d %s\n", s.a[0], s.a[1], s.v, s.bf, s.p);
  printf("%d %d %d %d\n", arr[0], arr[2], (int)sizeof arr, pa[1]);
  printf("%s %d %s %s\n", q, *r, str, *ps);
  printf("%d %s %d %s\n", *(int *)t[0], (char *)t[1], u != 0x6c6c6568u, (char *)u);
  printf("%g %s %d %d %d %d %d %d\n", f, ca, pp.a, pp.b, ppp->a, ppp->b, bo, after);
  printf("%d %d %d\n", arr2[0].a, arr2[0].b, arr2[1].b);
  printf("%f %f %f %f %d %d\n", __real__ z, __imag__ z, __real__ zf, __imag__ zf, __real__ zs, __imag__ zs);
  ZL(zl); ZL(zl2); ZL(zl3); ZL(zl4); ZL(zl5); ZL(zl6); ZL(zl7); ZL(zl8); ZL(arrz[0]); ZL(arrz[1]); ZL(sc.z); ZL(loc); ZL(au); ZL(*pz); ZL(f1); ZL(f3); ZL(f4);
  printf("\n%d %d %lld %g %g %g %d %d\n", __real__ zi, __imag__ zi, zr, zd, __real__ zdl, __imag__ zdl, sc.c, sc.tail);
  return 0; }
