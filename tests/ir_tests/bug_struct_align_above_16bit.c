/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A record alignment of 65536 or more was truncated to 0 in Sym.r. */
#include <stdio.h>
#include <stddef.h>
struct S { char c; } __attribute__((aligned(65536)));
struct T { char x; struct S s; char y; };
struct U { char c; } __attribute__((aligned(32768)));
int main(void)
{
  printf("%u %u\n", (unsigned)sizeof(struct S), (unsigned)_Alignof(struct S));
  printf("%u %u %u\n", (unsigned)sizeof(struct T), (unsigned)offsetof(struct T, s), (unsigned)offsetof(struct T, y));
  printf("%u %u\n", (unsigned)sizeof(struct U), (unsigned)_Alignof(struct U));
  return 0;
}
