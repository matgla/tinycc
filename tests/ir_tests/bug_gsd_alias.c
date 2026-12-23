/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* global_store_dse removes a store that is read through an `alias` or an `__asm__` label */
#include <stdio.h>
#include <stdlib.h>
#define NI __attribute__((noinline))
static void chk(int a,int b){ if (a!=b) abort(); }
int g[2] = {3,3}; extern int a[2] __attribute__((alias("g")));
NI int f(int x){ g[1] = x; int t = a[1]; g[1] = 7; chk(g[1],7); g[1] = 8; chk(g[1],8); return t; }
int main(void){ int r=f(5); printf("%d\n", r); return 0; }
