/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* floor(-0.0) and floorf(-0.0f) in lib/builtin.c return -1 instead of -0 */
#include <stdio.h>
#include <math.h>
__attribute__((noinline)) double fl(double x) { return floor(x); }
__attribute__((noinline)) float flf(float x) { return floorf(x); }
int main(void)
{
  volatile double z = 0.0; double nz = -z;
  volatile float zf = 0.0f; float nzf = -zf;
  printf("%g\n", fl(nz));
  printf("%g\n", (double)flf(nzf));
  printf("%g\n", fl(-0.5));
  printf("%g\n", fl(-2.0));
  return 0;
}
