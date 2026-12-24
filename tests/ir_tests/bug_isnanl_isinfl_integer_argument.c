/*
 *  TCC Tests - __builtin_isnanl / isinfl with an integer argument
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The classification builtins convert float <-> double only; an integer
 * operand reached the double helper (or the constant fold) as a bit pattern,
 * so a long long -1 was a NaN.  An integer operand is converted to double
 * first. */
#include <stdio.h>

#ifdef __TINYC__
#define NANL(x) __builtin_isnanl(x)
#define INFL(x) __builtin_isinfl(x)
#else
#define NANL(x) __builtin_isnan((long double)(x))
#define INFL(x) __builtin_isinf((long double)(x))
#endif

__attribute__((noinline)) int nl(int n) { return NANL(n) != 0; }
__attribute__((noinline)) int il(int n) { return INFL(n) != 0; }
__attribute__((noinline)) int ill(long long n) { return NANL(n) != 0; }
__attribute__((noinline)) int ilf(long long n) { return INFL(n) != 0; }

int main(void)
{
  printf("%d\n", nl(-1));
  printf("%d\n", nl(5));
  printf("%d\n", il(0x7ff00000));
  printf("%d\n", ill(-1LL));
  printf("%d\n", ill(0x7ff0000000000001LL));
  printf("%d\n", ilf(0x7ff0000000000000LL));
  printf("%d %d\n", NANL(-1LL), INFL(0x7ff0000000000000LL));
  return 0;
}
