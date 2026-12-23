/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* libtcc1 `__floatundisf` / `__floatundidf` round twice for an argument >= 2^63 (wrong last bit) */
#include <stdio.h>
#ifdef __TINYC__
extern float __floatundisf(unsigned long long a);
extern double __floatundidf(unsigned long long a);
#else
static float __floatundisf(unsigned long long a){ return (float)a;}
static double __floatundidf(unsigned long long a){ return (double)a;}
#endif
__attribute__((noinline)) float f(unsigned long long a){ return __floatundisf(a);}
__attribute__((noinline)) double d(unsigned long long a){ return __floatundidf(a);}
__attribute__((noinline)) float g(unsigned long long a){ return (float)a;}
__attribute__((noinline)) double h(unsigned long long a){ return (double)a;}
int main(void){
  unsigned long long x=0x8000008000000001ULL, y=0x8000000000000401ULL;
  printf("%a %a\n",(double)f(x),(double)g(x));
  printf("%a %a\n",d(y),h(y));
  return 0;}
