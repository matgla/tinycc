#include <stdio.h>

__attribute__((noinline)) void f(int _Complex z)
{
  int _Complex r;

  /* Report reproducer: negative parts of a narrow signed constant. */
  r = z + (short _Complex)(-1 - 2i);
  printf("%d %d\n", __real__ r, __imag__ r);
  r = z * (signed char _Complex)(-3 - 1i);
  printf("%d %d\n", __real__ r, __imag__ r);

  /* Same pattern for the other operators, and with the constant on the left. */
  r = z - (short _Complex)(-1 - 2i);
  printf("%d %d\n", __real__ r, __imag__ r);
  r = (short _Complex)(-1 - 2i) - z;
  printf("%d %d\n", __real__ r, __imag__ r);
  r = z / (signed char _Complex)(-1 + 1i);
  printf("%d %d\n", __real__ r, __imag__ r);
  r = (signed char _Complex)(-3 - 1i) * z;
  printf("%d %d\n", __real__ r, __imag__ r);
  r = z + (signed char _Complex)(-5 + 4i);
  printf("%d %d\n", __real__ r, __imag__ r);

  /* Neighbours that were already correct: positive parts, and unsigned
   * narrow constants (zero extension is right for those). */
  r = z + (short _Complex)(3 + 4i);
  printf("%d %d\n", __real__ r, __imag__ r);
  r = z * (unsigned char _Complex)(3 + 4u * 1ui);
  printf("%d %d\n", __real__ r, __imag__ r);
  r = z + (unsigned char _Complex)(200 + 100i);
  printf("%d %d\n", __real__ r, __imag__ r);
}

int main(void)
{
  int _Complex z;
  __real__ z = 20; __imag__ z = 8;
  f(z);
  return 0;
}
