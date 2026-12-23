/* docs/bugs: softcall-helper-binds-to-user-symbol */
#include <stdio.h>
static int fmin = 7;
static double fmax(double a, double b) { printf("mine "); return a + b; }
__attribute__((noinline)) double lo(double a, double b) { return __builtin_fmin(a, b); }
__attribute__((noinline)) double hi(double a, double b) { return __builtin_fmax(a, b); }
__attribute__((noinline)) float lf(float a, float b) { static float fminf; fminf = __builtin_fminf(a, b); return fminf; }
struct B { int a[40]; };
__attribute__((noinline)) void copy(struct B *d, struct B *s) { static int memcpy; memcpy++; *d = *s; }
int main(void) {
  static struct B x = {{1, 2}}, y;
  copy(&y, &x);
  printf("%g %d %g ", lo(1.0, 2.0), fmin, hi(1.0, 2.0));
  printf("%g %g %d\n", fmax(1.0, 2.0), (double)lf(3, 4), y.a[1]);
  return 0; }
