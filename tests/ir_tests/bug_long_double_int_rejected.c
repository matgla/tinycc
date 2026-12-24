/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* C11 6.7.2p2 allows `long double`, not `long double int`: the `long double`
 * rewrite of the type word did not mark the basic type as taken, so a trailing
 * `int` passed the "too many basic types" check.  An `int` before `double`
 * and `_BitInt(N) short` were accepted for the same reason.  Valid spellings
 * of the same types keep working. */
#include <stdio.h>

#if defined BAD1
long double int x;
#elif defined BAD2
long int double x;
#elif defined BAD3
int long double x;
#elif defined BAD4
_BitInt(32) short x;
#elif defined OK
long double a = 1.5L;
double long b = 2.5L;
long long c = 3;
long int d = 4;
int long e = 5;
unsigned long int f = 6;
_BitInt(12) g = 7;
unsigned _BitInt(12) h = 8;
#endif

int main(void)
{
#ifdef OK
  printf("%d %d %d %d %d %d %d %d\n", (int)a, (int)b, (int)c, (int)d, (int)e, (int)f, (int)g, (int)h);
#endif
  return 0;
}
