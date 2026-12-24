#include <stdio.h>

int main(void)
{
  _Complex int q = (10 + 4i) / (1 + 1i);
  printf("%d %d\n", __real__ q, __imag__ q);

  q = (10 + 4i) / (2 + 0i);
  printf("%d %d\n", __real__ q, __imag__ q);

  q = (10 + 4i) / 2;
  printf("%d %d\n", __real__ q, __imag__ q);

  q = 2 / (1 + 1i);
  printf("%d %d\n", __real__ q, __imag__ q);

  q = (-10 - 4i) / (1 + 1i);
  printf("%d %d\n", __real__ q, __imag__ q);

  q = (-7 - 7i) / (1 - 1i);
  printf("%d %d\n", __real__ q, __imag__ q);

  _Complex unsigned int uq = (10u + 4ui) / (1u + 1ui);
  printf("%u %u\n", __real__ uq, __imag__ uq);

  uq = (10u + 4ui) / 2u;
  printf("%u %u\n", __real__ uq, __imag__ uq);

  _Complex short sq = (_Complex short)(10 + 4i) / (_Complex short)(1 + 1i);
  printf("%d %d\n", __real__ sq, __imag__ sq);

  _Complex long lq = (_Complex long)(10 + 4i) / (_Complex long)(1 + 1i);
  printf("%ld %ld\n", __real__ lq, __imag__ lq);

  /* Non-constant division: the component-wise runtime path. */
  _Complex int a = 10 + 4i;
  _Complex int b = 1 + 1i;
  q = a / b;
  printf("%d %d\n", __real__ q, __imag__ q);
  return 0;
}
