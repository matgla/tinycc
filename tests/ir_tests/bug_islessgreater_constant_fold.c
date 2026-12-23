/*
 *  TCC Tests - __builtin_islessgreater of constants
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The islessgreater arm emitted two soft-float libcalls for any operands.
 * At file scope there is no code to put them in and the compiler crashed
 * (SIGSEGV) on `static int a = __builtin_islessgreater(1.0, 2.0);`.  Constant
 * operands fold now. */
#include <stdio.h>

static int a = __builtin_islessgreater(1.0, 2.0);
static int b = __builtin_islessgreater(1.0f, 1.0f);
static const double t[2] = {__builtin_islessgreater(1.0f, 1.0f) + 0.5, 2.0};
static int n = __builtin_islessgreater(__builtin_nan(""), 1.0);
static int c = __builtin_islessgreater(3.0f, 2.0);

__attribute__((noinline)) int rt(double x, double y) { return __builtin_islessgreater(x, y); }

int main(void)
{
  printf("%d %d %g %g %d %d\n", a, b, t[0], t[1], n, c);
  printf("%d %d %d\n", rt(1.0, 2.0), rt(2.0, 2.0), rt(__builtin_nan(""), 1.0));
  printf("%d\n", __builtin_islessgreater(-0.0, 0.0));
  return 0;
}
