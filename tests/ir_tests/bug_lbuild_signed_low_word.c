/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* lbuild ORs a signed 32-bit low word into a 64-bit value; known_bits (and ssa:fold) sign-extend it */
#include <stdio.h>
static inline long long pi(long long a){ long long o = a++; return o ^ (a << 1); }
__attribute__((noinline)) long long k3(void){ return pi(0x80000000LL); }
int main(void){ printf("%llx\n", (unsigned long long)k3()); return 0; }
