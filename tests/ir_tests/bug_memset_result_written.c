/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* small_global_memset_to_store drops a memset call whose result is the base of a store */
#include <stdio.h>
#include <string.h>
int g8[2] = {0x11111111, 0x22222222};
__attribute__((noinline)) int f(int v) {
  ((int *)memset(&g8[0], 0, 4))[1] = v;
  return g8[0] + g8[1];
}
int main(void) { printf("%d\n", f(9)); return 0; }
