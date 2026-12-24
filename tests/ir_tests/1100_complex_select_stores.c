#include <stdio.h>
#include <complex.h>

__attribute__((noinline)) float f2(float x, float y, int c) { float _Complex z = x + y * I; float _Complex w = c ? z : -z; return cimagf(w); }
__attribute__((noinline)) float f_conj(float x, float y, int c) { float _Complex z = x + y * I; float _Complex w = c ? z : -z; return cimagf(conjf(w)); }
__attribute__((noinline)) float f_direct(float x, float y, int c) { float _Complex z = x + y * I; return cimagf(c ? z : -z); }
__attribute__((noinline)) float f_direct_conj(float x, float y, int c) { float _Complex z = x + y * I; return cimagf(conjf(c ? z : -z)); }
__attribute__((noinline)) float f_real(float x, float y, int c) { float _Complex z = x + y * I; float _Complex w = c ? z : -z; return crealf(w); }

int main(void)
{
  printf("%g %g\n", f2(2, 5, 0), f2(2, 5, 1));
  printf("%g %g\n", f_conj(2, 5, 0), f_conj(2, 5, 1));
  printf("%g %g\n", f_direct(2, 5, 0), f_direct(2, 5, 1));
  printf("%g %g\n", f_direct_conj(2, 5, 0), f_direct_conj(2, 5, 1));
  printf("%g %g\n", f_real(2, 5, 0), f_real(2, 5, 1));
  return 0;
}
