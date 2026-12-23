/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Hard-float prologue moves float parameters over a double parameter before unpacking it */
// float-abi: hard
#include <stdio.h>
__attribute__((noinline)) double f(double a, float b, float d)
{
  float s = b;
  for (int i = 0; i < 4; i++) s += d * s;
  return a + s;
}
int main(void)
{
  printf("%.4f\n", f(1.5, 2, 0.25f));
  return 0;
}
