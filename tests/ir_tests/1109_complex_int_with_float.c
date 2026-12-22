#include <stdio.h>

/* _Complex int with a floating scalar operand: result is floating _Complex. */
__attribute__((noinline)) void f_div(double s)
{
  _Complex int z = 7 + 9i;
  _Complex double q = z / s;
  printf("%f %f\n", __real__ q, __imag__ q);
}
__attribute__((noinline)) void g_div(double s)
{
  _Complex int z = 3 + 4i;
  _Complex double q = s / z;
  printf("%f %f\n", __real__ q, __imag__ q);
}
__attribute__((noinline)) void h_add_mul(double s)
{
  _Complex int z = 3 + 4i;
  _Complex double a = z + s;
  _Complex double b = z * s;
  _Complex double c = s + z;
  _Complex double d = s * z;
  printf("%f %f\n", __real__ a, __imag__ a);
  printf("%f %f\n", __real__ b, __imag__ b);
  printf("%f %f\n", __real__ c, __imag__ c);
  printf("%f %f\n", __real__ d, __imag__ d);
}
/* Same, with a float scalar and a runtime _Complex int operand. */
__attribute__((noinline)) void f_float(float s, _Complex int z)
{
  _Complex float q = z / s;
  _Complex float a = z + s;
  _Complex float b = s * z;
  printf("%f %f\n", (double)__real__ q, (double)__imag__ q);
  printf("%f %f\n", (double)__real__ a, (double)__imag__ a);
  printf("%f %f\n", (double)__real__ b, (double)__imag__ b);
}
/* Equality / inequality between an integer _Complex and a floating operand. */
__attribute__((noinline)) void f_cmp(_Complex int z)
{
  printf("%d %d %d %d\n", z == 3.0 + 4.0i, z != 3.0 + 4.0i, z == 3.0, z == 4.0);
}

/* _Complex int with a floating _Complex operand. */
__attribute__((noinline)) double _Complex k1(double _Complex z) { return z + (2 + 3i); }
__attribute__((noinline)) double _Complex k2(double _Complex z) { return (2 + 3i) * z; }
__attribute__((noinline)) double _Complex k3(double _Complex z, int _Complex w) { return z * w; }
__attribute__((noinline)) float _Complex k4(float _Complex z) { return z * (2 + 3i); }
__attribute__((noinline)) double _Complex k5(double _Complex z) { return z * 3i; }
__attribute__((noinline)) double _Complex k6(double _Complex z) { return z * (2 + 0i); }
__attribute__((noinline)) double _Complex k7(double _Complex z) { return z * (-2 + 3i); }
__attribute__((noinline)) double _Complex k8(double _Complex z) { return z / (-2 + 3i); }
__attribute__((noinline)) double _Complex k9(_Complex int z) { return z * (1.0 + 2.0i); }
__attribute__((noinline)) double _Complex k10(_Complex int z) { return (1.0 + 2.0i) * z; }
__attribute__((noinline)) double _Complex k11(_Complex int z) { return z / (1.0 + 2.0i); }

/* Neighbouring cases that were already correct and must stay correct. */
__attribute__((noinline)) void control(_Complex int z, double _Complex zd)
{
  _Complex double a = z; /* plain conversion */
  _Complex double b = zd * (2.0 + 3.0i);
  _Complex int c = z + (1 + 2i);
  _Complex int d = z * 2;
  printf("%f %f\n", __real__ a, __imag__ a);
  printf("%f %f\n", __real__ b, __imag__ b);
  printf("%d %d\n", __real__ c, __imag__ c);
  printf("%d %d\n", __real__ d, __imag__ d);
}

int main(void)
{
  _Complex double d;
  float _Complex f;
  f_div(2.0);
  g_div(25.5);
  h_add_mul(2.5);
  f_float(2.0f, 7 + 9i);
  f_cmp(3 + 4i);
  f_cmp(3 + 0i);
  d = k1(1.0 + 2.0i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k2(1.0 + 2.0i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k3(1.0 + 2.0i, 2 + 3i); printf("%f %f\n", __real__ d, __imag__ d);
  f = k4(1.0f + 2.0fi); printf("%f %f\n", (double)__real__ f, (double)__imag__ f);
  d = k5(1.0 + 2.0i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k6(1.0 + 2.0i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k7(1.0 + 2.0i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k8(1.0 + 2.0i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k9(3 + 4i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k10(3 + 4i); printf("%f %f\n", __real__ d, __imag__ d);
  d = k11(3 + 4i); printf("%f %f\n", __real__ d, __imag__ d);
  control(3 + 4i, 1.0 + 2.0i);
  return 0;
}
