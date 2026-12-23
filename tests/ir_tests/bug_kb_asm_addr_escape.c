/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* known_bits keeps a stack slot's constant over calls when the slot's address reached them through an inline asm output */
#include <stdio.h>
void *gp;
__attribute__((noinline)) void reg(void *p){ gp = p; }
__attribute__((noinline)) void poke(int v){ *(int*)gp = v; }
__attribute__((noinline)) int f(int a){ int x[4]; void *t; __asm__ volatile("" : "=r"(t) : "0"(x)); x[0] = 5; x[1] = a; reg(t); poke(a); if (x[0] == 5) return a + 1; return a - 1; }
int main(void){ printf("%d\n", f(9)); return 0; }
