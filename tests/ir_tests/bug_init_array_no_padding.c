/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* An `.init_array.*` entry declared `aligned(8)` gets a zero entry appended: startup calls NULL */
#include <stdio.h>
static int order[4], n;
static void first(void) { order[n++] = 1; }
static void second(void) { order[n++] = 2; }
typedef void (*fn)(void);
__attribute__((section(".init_array.00200"), used, aligned(8))) static fn e1 = first;
__attribute__((section(".init_array.00300"), used)) static fn e2 = second;
int main(void)
{
  printf("%d %d %d\n", n, order[0], order[1]);
  return 0;
}
