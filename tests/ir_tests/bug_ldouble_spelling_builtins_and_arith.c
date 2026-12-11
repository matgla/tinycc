/*
 *  TCC Tests - long double results keep this build's long double spelling
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Long double is VT_DOUBLE | VT_LONG here; __builtin_infl/nanl/huge_vall
 * returned a bare VT_LDOUBLE and usual arithmetic conversions dropped
 * VT_LONG, so __builtin_complex and _Generic told them apart from other
 * long doubles.  Both now produce the declared spelling. */

#include <stdio.h>

#define KIND(x) _Generic((x), float: "float", double: "double", long double: "long double", default: "other")

static long double ld_var = 3.0L;
static double d_var = 2.0;

int main(void)
{
  long double _Complex a = __builtin_complex(1.0L, __builtin_infl());
  long double _Complex b = __builtin_complex(1.0L, 1.0L / 0.0L);
  long double _Complex c = __builtin_complex(__builtin_huge_vall(), ld_var + 1.0L);
  long double _Complex d = __builtin_complex(__builtin_nanl(""), ld_var * ld_var);
  printf("a %g %g\n", (double)__real__ a, (double)__imag__ a);
  printf("b %g %g\n", (double)__real__ b, (double)__imag__ b);
  printf("c %g %g\n", (double)__real__ c, (double)__imag__ c);
  printf("d nan=%d %g\n", __real__ d != __real__ d, (double)__imag__ d);

  printf("%s\n", KIND(__builtin_infl()));
  printf("%s\n", KIND(__builtin_nanl("")));
  printf("%s\n", KIND(__builtin_huge_vall()));
  printf("%s\n", KIND(1.0L / 0.0L));
  printf("%s\n", KIND(ld_var + 1.0L));
  printf("%s\n", KIND(ld_var + d_var));
  printf("%s\n", KIND(ld_var + 1));
  printf("%s\n", KIND(1 ? ld_var : d_var));
  printf("%s\n", KIND(ld_var + 1.0f));
  printf("%s\n", KIND((long double _Complex)0 + ld_var));
  /* neighbours that must stay as they are */
  printf("%s\n", KIND(d_var + 1.0f));
  printf("%s\n", KIND(1.0f + 1.0f));
  printf("%s\n", KIND(__builtin_inf()));
  printf("%s\n", KIND(__builtin_inff()));
  printf("%s\n", KIND(d_var + 1));
  printf("sizeof %d %d\n", sizeof(ld_var + d_var) == sizeof(long double),
         sizeof(__builtin_infl()) == sizeof(long double));
  printf("%g %g\n", (double)(ld_var + d_var), (double)__builtin_infl());
  return 0;
}
