/* long double and _Complex long double (caller side), see ld.c. */
#include <stdio.h>
struct LD { char c; long double x; };
long double l_add(long double, long double);
long double l_mix(int, long double, double, long double, float, int);
long double l_many(int, int, int, int, int, int, int, long double, int, long double);
long double l_third(void);
int l_cmp(long double, long double);
struct LD l_struct(struct LD, long double);
long double l_va(int, ...);
_Complex long double lc_mul(_Complex long double, _Complex long double);
_Complex long double lc_div(_Complex long double, _Complex long double);
_Complex long double lc_make(long double, int, long double);
long double lc_abs2(_Complex long double, double);
#define P(z) printf("%.21Lg %.21Lg\n", __real__ (z), __imag__ (z))
int main(void)
{
  volatile long double t = 1.0L / 3;
  printf("%.21Lg\n", l_add(t, 1.0L / 7));
  printf("%.21Lg\n", l_mix(1, 2.5L, 3.0, 4.25L, 5.0f, 6));
  printf("%.21Lg\n", l_many(1, 2, 3, 4, 5, 6, 7, 8.5L, 9, t));
  printf("%.21Lg %d\n", l_third(), l_third() == t);
  l_third(); /* a dropped st(0) result must be popped */
  printf("%d %d %d\n", l_cmp(1, 2), l_cmp(2, 2), l_cmp(3, 2));
  struct LD s = {'a', 1.5L};
  s = l_struct(s, t);
  printf("%c %.21Lg\n", s.c, s.x);
  printf("%.21Lg\n", l_va(5, 1.25L, 2, t, 4, 5.0L));
  P(lc_mul(1.5L + 2.0Li, t - 0.25Li));
  P(lc_div(1.5L + 2.0Li, t - 0.25Li));
  P(lc_make(t, 3, -4.0L));
  lc_make(1, 1, 1); /* both st(0) and st(1) popped */
  printf("%.21Lg\n", lc_abs2(3 + 4.0Li, 0.5));
  printf("%.21Lg\n", l_add(1e4000L, -1e4000L / 2));
  return 0;
}
