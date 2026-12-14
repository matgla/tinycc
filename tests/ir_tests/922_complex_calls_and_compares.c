/* _Complex results, arguments and compares the frontend lowers part by part:
 *  - a _Complex char/short returned packed in a register was then stored as
 *    if the value were its address;
 *  - an integer complex compared with a floating one read its imaginary part
 *    4 bytes in whatever its element size (_Complex long long);
 *  - a complex sum accumulated in place (`slot <- slot + x`) lost the store
 *    before it to dead_temp_local, which took the write for the read;
 *  - and the x86_64 SysV classes: float/double complex in xmm registers,
 *    integer complex in GPRs, also past the registers onto the stack. */
#include <stdio.h>

typedef _Complex double cd;

__attribute__((noinline)) static _Complex short cs(_Complex short a) { return a + a; }
__attribute__((noinline)) static _Complex char cc(_Complex char a) { return a * 2; }
__attribute__((noinline)) static _Complex long long cl(_Complex long long a, _Complex long long b) { return a + b; }
__attribute__((noinline)) static cd sum5(cd a, cd b, cd c, cd d, cd e) { return a + b * 2 + c * 3 + d * 4 + e * 5; }
__attribute__((noinline)) static _Complex float fdiv(_Complex float a, _Complex float b) { return a / b; }
__attribute__((noinline)) static cd ddiv(double s, cd a, cd b) { return s * a / b; }

int main(void)
{
  _Complex short s = cs(7 + 8i);
  _Complex char c = cc(1 + 2i);
  _Complex long long l = cl(5 + 6i, 6 + 7i);
  printf("%d %d %d %d %lld %lld\n", __real__ s, __imag__ s, __real__ c, __imag__ c, __real__ l, __imag__ l);

  volatile long long a = 1, b = -2;
  _Complex long long r;
  __real__ r = a;
  __imag__ r = b;
  _Complex short rs = (_Complex short)r;
  printf("%d %d %d %d\n", r == 1.0 - 2.0i, r != 1.0 - 2.0i, rs == 1.0f - 2.0if, r == 1.0 + 2.0i);

  cd t = sum5(1 + 1i, 2 + 2i, 3 + 3i, 4 + 4i, 5 + 5i);
  _Complex float q = fdiv(4.0f + 6.0if, 2.0f + 2.0if);
  cd u = ddiv(2, 4 + 6i, 2 + 2i);
  printf("%g %g %g %g %g %g\n", __real__ t, __imag__ t, __real__ q, __imag__ q, __real__ u, __imag__ u);
  return 0;
}
