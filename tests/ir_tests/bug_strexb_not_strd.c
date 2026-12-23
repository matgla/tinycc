/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* STREXB was decoded as an STRD by the emitter's cache: the stored register was
 * taken to hold the word at [base + 268], and the load of it was left out. */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-minline-atomics")
#endif
__attribute__((noinline)) unsigned h(unsigned a, unsigned b) { return a * 7u + b; }
__attribute__((noinline)) unsigned f(unsigned char *p, unsigned char k)
{
  (void)__atomic_exchange_n(p, k, __ATOMIC_RELAXED);
  unsigned w = ((unsigned *)p)[67];
  return h(1u, w);
}
static unsigned buf[80];
int main(void)
{
  buf[67] = 123456;
  printf("%u\n", f((unsigned char *)buf, 3));
  printf("%u\n", buf[0]);
  return 0;
}
