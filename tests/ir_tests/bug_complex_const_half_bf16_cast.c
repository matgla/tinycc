/*
 *  TCC IR tests - complex constants cast from or to _Float16 / __bf16
 *
 *  Pass: front end (gen_cast).  The complex-constant blocks ran before the
 *  half / bfloat16 ones and read a half's 16-bit image as an integer or a
 *  double: (_Complex float)(_Float16)1.5 was 15872.0.  A half source now
 *  becomes the float it stands for first, and a complex source for a half
 *  destination gives its real part first.
 */

#include <stdio.h>

_Complex float a = (_Complex float)(_Float16)1.5;
_Complex double b = (_Float16)-2.0;
_Float16 h = (_Float16)(1.5f + 2.0fi);
_Complex float cb = (_Complex float)(__bf16)3.0f;
__bf16 bf = (__bf16)(2.5f - 1.0fi);
_Float16 hi = (_Float16)(_Complex int)7;

int main(void)
{
  _Complex float la = (_Complex float)(_Float16)1.5;
  printf("%g %g\n", (double)__real__ a, (double)__imag__ a);
  printf("%g %g\n", __real__ b, __imag__ b);
  printf("%g\n", (double)h);
  printf("%g %g\n", (double)__real__ cb, (double)__imag__ cb);
  printf("%g\n", (double)bf);
  printf("%g\n", (double)hi);
  printf("%g %g\n", (double)__real__ la, (double)__imag__ la);
  return 0;
}
