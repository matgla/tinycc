/*
 *  TCC IR tests - _Complex double division stored to a global
 *
 *  Pass: Thumb code generation (tcc_gen_machine_store_mop, the complex double
 *  branch).  `a / b` stays one FDIV with a 128-bit result; stored to a global
 *  the destination is MACH_OP_SYMBOL, which the branch did not handle
 *  ("store_mop: unhandled dest kind 5 for complex double store").
 */

#include <stdio.h>

_Complex double g;
_Complex double garr[3];
static _Complex double s;

__attribute__((noinline)) void f(_Complex double a, _Complex double b)
{
  g = a / b;
}

__attribute__((noinline)) void h(_Complex double a, _Complex double b, int i)
{
  garr[i] = a / b;
  s = b / a;
}

int main(void)
{
  f(4.0 + 2.0i, 1.0 + 1.0i);
  printf("%g %g\n", __real__ g, __imag__ g);
  h(8.0 + 4.0i, 2.0 + 0.0i, 2);
  printf("%g %g\n", __real__ garr[2], __imag__ garr[2]);
  printf("%g %g\n", __real__ garr[0], __imag__ garr[0]);
  printf("%g %g\n", __real__ s, __imag__ s);
  return 0;
}
