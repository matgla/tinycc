/* docs/bugs: complex-mul-result-overwrites-operand (integer * and / wrote
 * the real half into an operand's temporary slot),
 * inline-label-addr-complex-sig-not-refused */
#include <stdio.h>

/* complex param, int return: crashes codegen at -O1/-O2/-Os */
static inline int lc1(_Complex int v) {
  void *a = &&L1;
  switch ((int)(long)a) { default: break; }
L1:
  return (int)__real__ v;
}

/* int param, complex return: imaginary part prints 0 at -O1/-O2/-Os */
static inline _Complex int lc2(int v) {
  void *a = &&L2;
  switch ((int)(long)a) { default: break; }
L2:
  _Complex int r;
  __real__ r = v; __imag__ r = v + 1;
  return r;
}

__attribute__((noinline)) _Complex double f(double x, double y) { return (x + y * 1.i) * 1.i; }
__attribute__((noinline)) _Complex double f2(_Complex double a) { return (a * a) * (a + 1.0); }
__attribute__((noinline)) _Complex float f3(float x) { _Complex float a = x + 2.0fi; return (a - 1) * (a * 1.fi); }
__attribute__((noinline)) void di(int a, int b, int c, int d) {
  volatile int va = a, vc = c;
  _Complex int r = (va + b * 1i) / (vc + d * 1i);
  _Complex int m = (va + b * 1i) * (vc + d * 1i);
  _Complex int s = (va + b * 1i) - (vc + d * 1i);
  _Complex long long l = ((long long)va + b * 1i) / (vc + d * 1i);
  _Complex int n = (r * m) / (s + 1);
  printf("%d %d %d %d %d %d %lld %lld %d %d\n", __real__ r, __imag__ r, __real__ m, __imag__ m, __real__ s, __imag__ s, __real__ l, __imag__ l, __real__ n, __imag__ n);
}
int main(void)
{
  _Complex double z = f(2, 3), w = f2(1.0 + 2.0i);
  _Complex float q = f3(3);
  printf("%d %d %d %d %d %d\n", (int)__real__ z, (int)__imag__ z, (int)__real__ w, (int)__imag__ w, (int)__real__ q, (int)__imag__ q);
  di(100, 40, 3, 2);
  _Complex int c;
  __real__ c = 7; __imag__ c = 8;
  printf("lc1 %d\n", lc1(c));
  printf("lc2 %d %d\n", (int)__real__ lc2(3), (int)__imag__ lc2(3));
  return 0;
}
