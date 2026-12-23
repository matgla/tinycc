/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A gnu89 `extern inline` body that a later definition replaced is still inlined at -O1 and up */
#include <stdio.h>
extern inline int f(int x) { return x + 1; }
int f(int x) { return x + 100; }
__attribute__((noinline)) int call(int x) { return f(x); }
int main(void) { printf("%d\n", call(1)); return 0; }
