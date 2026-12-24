#include <stdio.h>

#define NI __attribute__((noinline))

NI void scalar_cases(int x, float f, double d)
{
  printf("%g\n", __builtin_creal(x) / 2.0);
  printf("%g %g\n", __builtin_creal(f), __builtin_cimag(d));
  printf("%g %g\n", __builtin_crealf(x), __builtin_cimagf(f));
  printf("%g %g\n", (double)__builtin_creall(x), (double)__builtin_cimagl(d));
  printf("%d %d %d %d\n", (int)sizeof(__builtin_creal(x)),
         (int)sizeof(__builtin_cimag(f)), (int)sizeof(__builtin_cimagf(x)),
         (int)(sizeof(__builtin_creall(x)) == sizeof(long double)));
}

NI void complex_cases(_Complex float f, _Complex double d, _Complex long double ld)
{
  printf("%.17g\n", __builtin_creal(f) / 3.0);
  printf("%g %g\n", __builtin_crealf(d), __builtin_cimagf(d));
  printf("%g %g\n", __builtin_creal(f), __builtin_cimag(f));
  printf("%g %g\n", (double)__builtin_creall(f), (double)__builtin_cimagl(d));
  printf("%g %g\n", __builtin_creal(d), __builtin_cimag(d));
  printf("%g %g\n", (double)__builtin_creall(ld), (double)__builtin_cimagl(ld));
  printf("%d %d %d\n", (int)sizeof(__builtin_creal(f)),
         (int)sizeof(__builtin_cimagf(d)),
         (int)(sizeof(__builtin_conjl(ld)) == sizeof(_Complex long double)));
}

NI void int_complex_cases(_Complex int z)
{
  printf("%g %g\n", __builtin_creal(z), __builtin_cimag(z));
}

NI void conj_cases(_Complex float f, _Complex double d)
{
  _Complex float z1 = __builtin_conjf(d);
  _Complex double z2 = __builtin_conj(f);
  _Complex long double z3 = __builtin_conjl(d);
  _Complex float z4 = __builtin_conjf(f);
  printf("%g %g\n", __builtin_crealf(z1), __builtin_cimagf(z1));
  printf("%g %g\n", __builtin_creal(z2), __builtin_cimag(z2));
  printf("%g %g\n", (double)__builtin_creall(z3), (double)__builtin_cimagl(z3));
  printf("%g %g\n", __builtin_crealf(z4), __builtin_cimagf(z4));
  printf("%d %d %d\n", (int)(sizeof(__builtin_conjf(d)) == sizeof(_Complex float)),
         (int)(sizeof(__builtin_conj(f)) == sizeof(_Complex double)),
         (int)(sizeof(__builtin_conjl(d)) == sizeof(_Complex long double)));
}

int main(void)
{
  scalar_cases(7, 2.5f, 4.5);
  complex_cases(3.5f + 4.5fi, 1.5 + 2.5i, 5.5L + 6.5Li);
  int_complex_cases(3 + 4i);
  conj_cases(7.5f + 8.5fi, 9.5 + 10.5i);
  return 0;
}
