/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* libtcc1 `__floatundisf` / `__floatundidf` round twice for an argument >= 2^63 (wrong last bit) */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#if defined(__TINYC__) && !defined(__ARM_PCS_VFP)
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
static uint32_t fbits(float v){ uint32_t u; memcpy(&u, &v, 4); return u; }
static uint64_t dbits(double v){ uint64_t u; memcpy(&u, &v, 8); return u; }
int main(void){
  unsigned long long x=0x8000008000000001ULL, y=0x8000000000000401ULL;
  printf("%08lx %08lx\n",(unsigned long)fbits(f(x)),(unsigned long)fbits(g(x)));
  printf("%016llx %016llx\n",(unsigned long long)dbits(d(y)),(unsigned long long)dbits(h(y)));
  return 0;}
