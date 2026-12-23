/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* uninit_ub collapses a function on a read that sits after __builtin_longjmp / __builtin_trap */
#include <stdio.h>
void *buf[5];
volatile int sink;
__attribute__((noinline)) void thrower(int v) { int x; __builtin_longjmp(buf, 1); sink = x + v; for (;;) {} }
int main(void) { if (__builtin_setjmp(buf) == 0) { thrower(1); } puts("back"); return 0; }
