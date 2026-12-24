#include <stdio.h>

static const double _Complex g3 = 1.5 + 2.0i;
static const float _Complex gf = 1.5f + 2.0fi;
static const long double _Complex gl = 1.5L + 2.0Li;
static const int _Complex gi = 3 + 4i;
static const float _Complex gfold = (1.5f + 2.0fi) * (2.0f - 1.0fi);
static const float _Complex gneg = -(1.5f + 2.0fi);
static double _Complex gmut = 1.5 + 2.0i;
const double _Complex gd = 1.5 + 2.0i;

__attribute__((noinline)) double get_imag_double(void) { return __imag__ g3; }
__attribute__((noinline)) double get_real_double(void) { return __real__ g3; }
__attribute__((noinline)) float get_imag_float(void) { return __imag__ gf; }
__attribute__((noinline)) long double get_imag_ldouble(void) { return __imag__ gl; }
__attribute__((noinline)) int get_imag_int(void) { return __imag__ gi; }
__attribute__((noinline)) int get_real_int(void) { return __real__ gi; }
__attribute__((noinline)) double get_imag_fold(void) { return __imag__ gfold; }
__attribute__((noinline)) double get_real_fold(void) { return __real__ gfold; }
__attribute__((noinline)) double get_imag_neg(void) { return __imag__ gneg; }
__attribute__((noinline)) double get_imag_global(void) { return __imag__ gd; }
__attribute__((noinline)) double get_imag_mutable(void) { return __imag__ gmut; }
__attribute__((noinline)) double get_imag_volatile(void) {
  return __imag__ *(volatile double _Complex *)&g3;
}
__attribute__((noinline)) double imag_of(_Complex double z) { return __imag__ z; }
__attribute__((noinline)) double real_plus_imag(_Complex double z) {
  return __real__ z + __imag__ z;
}

int main(void) {
  printf("%f %f\n", get_real_double(), get_imag_double());
  printf("%f %f\n", (double)__real__ gf, (double)get_imag_float());
  printf("%Lf %Lf\n", __real__ gl, get_imag_ldouble());
  printf("%d %d\n", get_real_int(), get_imag_int());
  printf("%f %f\n", get_real_fold(), get_imag_fold());
  printf("%f\n", get_imag_neg());
  printf("%f %f\n", __real__ gd, get_imag_global());
  printf("%f %f\n", get_imag_mutable(), get_imag_volatile());
  printf("%f %f\n", imag_of(g3), real_plus_imag(g3));
  return 0;
}
