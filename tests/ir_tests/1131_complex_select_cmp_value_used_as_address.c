#include <stdio.h>

__attribute__((noinline)) int cmpf(float _Complex a, float _Complex b, int c)
{ return (c ? a : b) == b; }
__attribute__((noinline)) int cmpf_ne(float _Complex a, float _Complex b, int c)
{ return (c ? a : b) != b; }
__attribute__((noinline)) int cmpf_rhs(float _Complex a, float _Complex b, int c)
{ return a == (c ? a : b); }
__attribute__((noinline)) int cmpf_both(float _Complex a, float _Complex b, int c)
{ return (c ? a : b) == (c ? b : a); }
__attribute__((noinline)) int cmpf_const(float _Complex a, int c)
{ return (c ? a : 1 + 2i) == (1 + 2i); }
__attribute__((noinline)) int cmpd(double _Complex a, double _Complex b, int c)
{ return (c ? a : b) == b; }
__attribute__((noinline)) int cmpd_ne(double _Complex a, double _Complex b, int c)
{ return (c ? a : b) != b; }
__attribute__((noinline)) int cmpd_rhs(double _Complex a, double _Complex b, int c)
{ return a == (c ? a : b); }
__attribute__((noinline)) int cmpd_both(double _Complex a, double _Complex b, int c)
{ return (c ? a : b) == (c ? b : a); }

int main(void)
{
  float _Complex fa = 1 + 2i, fb = 3 + 4i;
  double _Complex da = 1 + 2i, db = 3 + 4i;
  printf("%d %d\n", cmpf(1 + 2i, 3 + 4i, 0), cmpf(1 + 2i, 3 + 4i, 1));
  printf("%d %d\n", cmpf_ne(1 + 2i, 3 + 4i, 0), cmpf_ne(1 + 2i, 3 + 4i, 1));
  printf("%d %d\n", cmpf_rhs(1 + 2i, 3 + 4i, 0), cmpf_rhs(1 + 2i, 3 + 4i, 1));
  printf("%d %d\n", cmpf_both(1 + 2i, 3 + 4i, 0), cmpf_both(1 + 2i, 3 + 4i, 1));
  printf("%d %d %d\n", cmpf_const(1 + 2i, 1), cmpf_const(3 + 4i, 1), cmpf_const(3 + 4i, 0));
  printf("%d %d\n", (fa == fb), (fa != fb));
  printf("%d %d\n", cmpd(1 + 2i, 3 + 4i, 0), cmpd(1 + 2i, 3 + 4i, 1));
  printf("%d %d\n", cmpd_ne(1 + 2i, 3 + 4i, 0), cmpd_ne(1 + 2i, 3 + 4i, 1));
  printf("%d %d\n", cmpd_rhs(1 + 2i, 3 + 4i, 0), cmpd_rhs(1 + 2i, 3 + 4i, 1));
  printf("%d %d\n", cmpd_both(1 + 2i, 3 + 4i, 0), cmpd_both(1 + 2i, 3 + 4i, 1));
  printf("%d %d\n", (da == db), (da != db));
  return 0;
}
