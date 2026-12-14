/* Unary minus of a _Complex value negates both parts (the scalar FNEG flipped
 * only the real half), for locals, globals, array elements and lvalues
 * through a pointer -- `~*p` and `-*p` used to fail with "pointer
 * expected". */
#include <stdio.h>

_Complex double g = 1.5 + 2.5i;
_Complex long double gl = 1.5L + 2.5Li;
_Complex float gf = 1.5f + 2.5if;
_Complex double arr[3] = {1, 2 + 3i, 4 - 5i};

__attribute__((noinline)) _Complex double negp(_Complex double *t) { return -*t; }
__attribute__((noinline)) _Complex double conjp(_Complex double *t) { return ~*t; }
__attribute__((noinline)) _Complex long double neglp(_Complex long double *t) { return -*t; }
__attribute__((noinline)) _Complex float negfp(_Complex float *t) { return -*t; }
double testit(double _Complex *t) { return *t == 0.0 ? 0.0 : -*t; }

static void pr(const char *n, double re, double im) { printf("%s %g %g\n", n, re, im); }

int main(int argc, char **argv)
{
  int i = argc;
  (void)argv;
  _Complex double a = -g, b = ~g, c = -arr[i], d = ~arr[i + 1];
  _Complex long double e = -gl, f = ~gl;
  _Complex float h = -gf, k = ~gf;
  pr("-g", __real__ a, __imag__ a);
  pr("~g", __real__ b, __imag__ b);
  pr("-arr", __real__ c, __imag__ c);
  pr("~arr", __real__ d, __imag__ d);
  pr("-gl", (double)__real__ e, (double)__imag__ e);
  pr("~gl", (double)__real__ f, (double)__imag__ f);
  pr("-gf", __real__ h, __imag__ h);
  pr("~gf", __real__ k, __imag__ k);
  a = negp(&g);
  b = conjp(&g);
  e = neglp(&gl);
  h = negfp(&gf);
  pr("-*p", __real__ a, __imag__ a);
  pr("~*p", __real__ b, __imag__ b);
  pr("-*pl", (double)__real__ e, (double)__imag__ e);
  pr("-*pf", __real__ h, __imag__ h);
  /* the sign of a zero part flips too */
  _Complex double z = 0.0, nz = -z;
  printf("%g %d %d\n", testit(&g), __builtin_signbit(__real__ nz) != 0, __builtin_signbit(__imag__ nz) != 0);
  return 0;
}
