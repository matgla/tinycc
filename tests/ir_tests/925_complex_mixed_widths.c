/* _Complex arithmetic across element widths (float, double, long double),
 * complex with a scalar of another width, constants, and __real__/__imag__
 * of the results.  The narrower complex operand is converted first: the
 * component code read its imaginary part at the wider element's offset.  A
 * converted operand's temp was also reused under the result, the imaginary
 * half of a 16/32-byte rvalue was taken with a register shift, and on ARM a
 * constant complex double divisor reached __divdc3 with its real half twice. */
#include <stdio.h>
#define P(n, z) printf("%s %g %g\n", n, (double)__real__ (z), (double)__imag__ (z))
int main(int argc, char **argv) {
  volatile int one = argc;
  _Complex long double e = 1.5L + 2.0Li;
  _Complex float f = -0.5f + 0.25if;
  _Complex double d = -0.5 + 0.25i;
  long double sl = 4.0L * one; float sf = 0.5f * one; double sd = 3.0 * one;
  P("e+f", e + f); P("e-d", e - d); P("e*f", e * f); P("e/d", e / d); P("f+e", f + e); P("d*e", d * e);
  P("d+f", d + f); P("f-d", f - d); P("f*d", f * d); P("d/f", d / (f + 1));
  P("sl+f", sl + f); P("f*sl", f * sl); P("sf+e", sf + e); P("sd*f", sd * f); P("f/sd", f / sd); P("sl/f", sl / f);
  printf("%d %d %d\n", e == e + f - f, d == f, (_Complex float)d == f);
  P("c1", (1.5L + 2.0Li) + (-0.5f + 0.25if)); P("c2", (1.5 + 2.0i) * (2.0f + 1.0if));
  return 0;
}
