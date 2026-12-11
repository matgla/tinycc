/*
 *  TCC Tests - phi copies must not share instruction 0's side-table entries
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ra_resolve_phis (ir/regalloc_phi.c) emitted its ASSIGN copies with
 * orig_index 0, the key of the function's first instruction in every
 * orig_index-keyed side table.  zero_half64 marks the high word of the first
 * instruction here (`a + b`, read only through its low word) dead, and codegen
 * then skipped the high-word move of each 64-bit phi copy too: on the path
 * that does not take the `if`, `v` reached the join with a stale high word.
 * f_and is the and64_narrow shape the bug was found through (the narrowed
 * AND is what makes the ADD's high word unread); f_trunc gets there without
 * it.  f_keep reads the ADD's high word, so nothing is marked dead. */
#include <stdint.h>
#include <stdio.h>

static unsigned G[8] = {3, 1, 4, 1, 5, 9, 2, 6};

__attribute__((noinline)) uint64_t f_and(uint64_t a, uint64_t b, unsigned c)
{
  uint64_t v = a | G[(a + b) & 7];
  uint64_t w = v;
  if (c & 1)
    v += b * 0x10001ull;
  return (v >> 32) * 7 + (w ^ v);
}

__attribute__((noinline)) uint64_t f_trunc(uint64_t a, uint64_t b, unsigned c)
{
  unsigned lo = (unsigned)(a + b);
  uint64_t v = a * 5u + lo;
  uint64_t w = v;
  if (c & 1)
    v += b << 20;
  return (v >> 32) * 7 + (w ^ v);
}

__attribute__((noinline)) uint64_t f_keep(uint64_t a, uint64_t b, unsigned c)
{
  uint64_t s = a + b;
  uint64_t v = a | G[s & 7];
  uint64_t w = v;
  if (c & 1)
    v += b * 0x10001ull;
  return (v >> 32) * 7 + (w ^ v) + (s >> 40);
}

int main(void)
{
  for (unsigned k = 0; k < 4; k++)
  {
    uint64_t a = 0x123456789abcdefull * (k + 1), b = 0xfedcba987654321ull + k;
    printf("%llx %llx %llx\n", (unsigned long long)f_and(a, b, k), (unsigned long long)f_trunc(a, b, k),
           (unsigned long long)f_keep(a, b, k));
  }
  return 0;
}
