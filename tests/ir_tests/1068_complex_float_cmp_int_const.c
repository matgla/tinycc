/* Floating _Complex == / != against a _Complex int constant (3+4i): the
 * packed constant (real in the low word, imag in the high word) was
 * converted whole to the real part and the imaginary part was taken as 0,
 * so 3+4i == 3+4i compared against 17179869187+0i and was false
 * (docs/bugs/complex-float-cmp-int-complex-const-operand-misread.md). */
#include <stdio.h>

__attribute__((noinline)) int eq_d(double _Complex a)       { return a == (3 + 4i); }
__attribute__((noinline)) int ne_d(double _Complex a)       { return a != (3 + 4i); }
__attribute__((noinline)) int eq_d_swap(double _Complex a)  { return (3 + 4i) == a; }
__attribute__((noinline)) int eq_f(_Complex float f)        { return f == (3 + 4i); }
__attribute__((noinline)) int ne_f(_Complex float f)        { return f != (3 + 4i); }
__attribute__((noinline)) int eq_ld(_Complex long double e) { return e == (3 + 4i); }
__attribute__((noinline)) int eq_scalar_d(double _Complex a) { return a == 3.0; }

int main(void) {
  double _Complex d = 3 + 4i;
  _Complex float f = 3 + 4i;
  _Complex long double e = 3 + 4i;
  printf("%d %d %d\n", eq_d(d), ne_d(d), eq_d_swap(d));
  printf("%d %d\n", eq_d(3 - 4i), ne_d(3 - 4i));
  printf("%d %d\n", eq_d(-3 + 4i), ne_d(-3 + 4i));
  printf("%d %d\n", eq_d(-3 - 4i), ne_d(-3 - 4i));
  printf("%d %d\n", eq_d(4i), eq_d(0 + 4i));   /* real half of the constant is 0 */
  printf("%d %d %d\n", eq_f(f), ne_f(f), eq_f(3 - 4i));
  printf("%d\n", eq_ld(e));
  printf("%d %d\n", eq_scalar_d(3 + 0i), eq_scalar_d(d)); /* scalar const: imag is 0 */
  return 0;
}