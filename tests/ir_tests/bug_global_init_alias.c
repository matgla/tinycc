/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* global_init folds a static to its initialiser although an `alias` of it is written */
#include <stdio.h>
static int x = 3;
extern int ax __attribute__((alias("x")));
__attribute__((noinline)) void w(int v){ ax = v; }
__attribute__((noinline)) int r(void){ return x; }
int main(void){ int a=r(); w(8); printf("%d %d\n",a,r()); return 0; }
