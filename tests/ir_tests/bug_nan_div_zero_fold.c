/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A constant `NaN / 0.0` in a static initializer folds to infinity */
#include <stdio.h>
static double a = __builtin_nan("") / 0.0;
static float b = __builtin_nanf("") / 0.0f;
static double c = (0.0 / 0.0) / 0.0;
int main(void)
{
  printf("%d\n", a != a);
  printf("%d\n", b != b);
  printf("%d\n", c != c);
  return 0;
}
