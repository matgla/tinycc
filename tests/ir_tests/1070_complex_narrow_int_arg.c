#include <stdio.h>

/* _Complex short / _Complex char arguments must take one register
 * (4 / 2 bytes), like the callee's descriptor, not two.  Arguments after
 * a narrow complex argument were read one register off. */

__attribute__((noinline)) void f_short(_Complex short a, int b, int c, int d, int e)
{
  printf("%d %d %d %d %d %d\n", (int)__real__ a, (int)__imag__ a, b, c, d, e);
}

__attribute__((noinline)) void g_short(short x, short y, int b)
{
  _Complex short a;
  __real__ a = x;
  __imag__ a = y;
  f_short(a, b, b + 1, b + 2, b + 3);
}

__attribute__((noinline)) void f_char(_Complex char a, int b, int c, int d, int e)
{
  printf("%d %d %d %d %d %d\n", (int)__real__ a, (int)__imag__ a, b, c, d, e);
}

__attribute__((noinline)) void g_char(char x, char y, int b)
{
  _Complex char a;
  __real__ a = x;
  __imag__ a = y;
  f_char(a, b, b + 1, b + 2, b + 3);
}

/* Narrow complex argument after a scalar argument. */
__attribute__((noinline)) void h_short(int b, _Complex short a, int c, int d, int e)
{
  printf("%d %d %d %d %d %d\n", b, (int)__real__ a, (int)__imag__ a, c, d, e);
}

/* Narrow complex argument in a stack slot, followed by another argument. */
__attribute__((noinline)) void k_short(int a0, int a1, int a2, int a3, _Complex short a, int b)
{
  printf("%d %d %d %d %d %d %d\n", a0, a1, a2, a3, (int)__real__ a, (int)__imag__ a, b);
}

/* Neighbouring complex types whose caller/callee sizes already agreed. */
__attribute__((noinline)) void f_float(_Complex float a, int b, int c)
{
  printf("%g %g %d %d\n", __real__ a, __imag__ a, b, c);
}

__attribute__((noinline)) void f_double(_Complex double a, int b, int c)
{
  printf("%g %g %d %d\n", __real__ a, __imag__ a, b, c);
}

__attribute__((noinline)) void f_int(_Complex int a, int b, int c)
{
  printf("%d %d %d %d\n", (int)__real__ a, (int)__imag__ a, b, c);
}

int main(void)
{
  g_short(3, 4, 10);
  g_char(5, 6, 20);
  h_short(30, 7 + 8i, 31, 32, 33);
  k_short(40, 41, 42, 43, 9 + 10i, 44);
  f_float(1.5f + 2.5fi, 50, 51);
  f_double(3.5 + 4.5i, 60, 61);
  f_int(11 + 12i, 70, 71);
  return 0;
}
