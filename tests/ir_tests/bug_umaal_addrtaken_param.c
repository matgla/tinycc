/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ra:umaal reads an address-taken PARAM after a call or store that changed it */
#include <stdint.h>
#include <stdio.h>
__attribute__((noinline)) void esc(uint32_t *p) { *p += 3; }
__attribute__((noinline)) uint64_t f(uint32_t a, uint32_t b, uint32_t c)
{
  uint32_t *q = &c;
  uint64_t z = c;          /* read of c before the call */
  uint64_t t = (uint64_t)a * b;
  esc(q);                  /* changes c */
  return t + z;
}
int main(void)
{
  printf("%llx\n", (unsigned long long)f(0x10000, 0x10000, 5));
  return 0;
}
