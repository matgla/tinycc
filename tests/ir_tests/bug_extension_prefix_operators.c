/*
 *  TCC Tests - __extension__ before a prefix operator
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* unary() implements the prefix operators itself, but __extension__ is not in
 * its switch: the operator after it went to older duplicate arms in
 * unary_primary.  `__extension__ &ca[2]` folded the element's address away
 * (the pointer was ca + 0), and `__extension__ -z` on a _Complex float
 * negated only the real part.  The prefix is skipped before the dispatch. */
#include <stdio.h>

static const int ca[3] = {11, 22, 33};
static const int *p = __extension__ &ca[2];

__attribute__((noinline)) float _Complex neg(float _Complex z) { return __extension__ -z; }
__attribute__((noinline)) double _Complex negd(double _Complex z) { return __extension__ -z; }

int main(void)
{
  const int *q = __extension__ &ca[1];
  int i = 5, j = 0;
  volatile float re = 1.5f, im = 2.0f;
  float _Complex z = __builtin_complex((float)re, (float)im);
  double _Complex w = __builtin_complex(1.0, 2.0);
  float _Complex r = neg(z);
  double _Complex rd = negd(w);
  printf("%d %d\n", *p, *q);
  printf("%d %d %d\n", __extension__ !i, __extension__ ~j, __extension__ - i);
  printf("%d\n", __extension__ ++i);
  printf("%d\n", __extension__ --i);
  printf("%d\n", __extension__ *q);
  printf("%g %g %g %g\n", (double)__real__ r, (double)__imag__ r, __real__ rd, __imag__ rd);
  return 0;
}
