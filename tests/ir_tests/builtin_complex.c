/* __builtin_complex(re, im): the complex number of those parts (gcc), a
   constant when both are; an infinite or NaN imaginary part stays there
   (re + im * I would make the real part NaN). */
#include <stdio.h>

static double _Complex sd = __builtin_complex(1.0, 2.0);
static float _Complex sf = __builtin_complex(3.0f, __builtin_inff());

typedef union
{
  double _Complex z;
  double p[2];
} dparts;

typedef union
{
  float _Complex z;
  float p[2];
} fparts;

__attribute__((noinline)) double _Complex make(double re, double im)
{
  return __builtin_complex(re, im);
}

__attribute__((noinline)) float _Complex makef(float re, float im)
{
  return __builtin_complex(re, im);
}

int main(void)
{
  dparts a = {.z = sd}, b = {.z = make(5.0, __builtin_inf())}, c;
  fparts d = {.z = sf}, e = {.z = makef(-1.5f, __builtin_nanf(""))};
  volatile double x = 7.0, y = -8.0;

  c.z = __builtin_complex(x, y) * 2.0;
  printf("static %g %g\n", a.p[0], a.p[1]);
  printf("static float %g %s\n", d.p[0], d.p[1] > 1e38f ? "inf" : "finite");
  printf("runtime %g %s\n", b.p[0], b.p[1] > 1e308 ? "inf" : "finite");
  printf("runtime float %g %s\n", e.p[0], e.p[1] != e.p[1] ? "nan" : "number");
  printf("expr %g %g\n", c.p[0], c.p[1]);
  printf("has %d\n", __has_builtin(__builtin_complex));
  return 0;
}
