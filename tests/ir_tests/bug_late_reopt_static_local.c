/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Late re-optimization defines a function's static locals a second time */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fno-drop-unused-statics")
#endif
extern const int __start_myset[], __stop_myset[];
static int dead;
void reg(int v)
{
  static const int entry __attribute__((section("myset"), used)) = 7;
  dead = v;
}
int main(void)
{
  const int *volatile b = __start_myset, *volatile e = __stop_myset;
  const int *p;
  int n = 0, s = 0;
  reg(1);
  for (p = b; p != e; p++) { n++; s += *p; }
  printf("%d %d\n", n, s);
  return 0;
}
