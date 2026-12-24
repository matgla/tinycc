#include <stdio.h>
#include <complex.h>

#define NI __attribute__((noinline))
#define P(z) do { double _r = __real__(z), _i = __imag__(z); printf("%g %g\n", _r, _i); } while (0)

/* Widening a float complex product to double complex: the conversion must
 * not reuse the product's own temp slot. */
NI void widen(double complex a, float complex b, float s)
{
  double complex p = a + s;
  double complex q = s * b;
  P(p);
  P(q);
}

/* Same widening without the earlier complex operation: the pattern that
 * was already correct. */
NI void widen_alone(float complex b, float s)
{
  double complex q = s * b;
  P(q);
}

/* Two complex products in one expression: each product's temp slot must
 * stay reserved while it is still on the vstack. */
NI void two_sub(_Complex double a, _Complex double b, _Complex double c, _Complex double d)
{
  _Complex double r = (a * b) - (c * d);
  P(r);
}

NI void two_add(_Complex double a, _Complex double b, _Complex double c, _Complex double d)
{
  _Complex double r = (a * b) + (c * d);
  P(r);
}

NI void two_mul(_Complex double a, _Complex double b, _Complex double c, _Complex double d)
{
  _Complex double r = (a * b) * (c * d);
  P(r);
}

int main(void)
{
  widen(1.0 + 2.0 * I, 3.0f + 1.0f * I, 3.0f);
  widen_alone(3.0f + 1.0f * I, 3.0f);
  two_sub(1 + 2i, 3 + 4i, 5 + 6i, 7 + 8i);
  two_add(1 + 2i, 3 + 4i, 5 + 6i, 7 + 8i);
  two_mul(1 + 2i, 3 + 4i, 5 + 6i, 7 + 8i);
  return 0;
}
