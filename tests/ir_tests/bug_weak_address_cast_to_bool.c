/*
 *  TCC Tests - cast of a weak symbol's address to _Bool
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* gen_cast folded (_Bool)&sym to 1 for every symbol address.  The address of
 * a weak symbol that is not defined is null, so the cast is 0 and must be
 * decided at run time (link time). A non-weak symbol keeps the folded 1. */
#include <stdio.h>

extern int w __attribute__((weak));
extern void wf(void) __attribute__((weak));
int d = 5;
void df(void) {}

int main(void)
{
  _Bool a = (_Bool)&w;
  _Bool b = wf;
  int c = (_Bool)&w;
  _Bool e = (_Bool)&d;
  _Bool f = df;
  printf("%d\n", a);
  printf("%d\n", b);
  printf("%d\n", c);
  printf("%d\n", e);
  printf("%d\n", f);
  printf("%d\n", &w != 0);
  return 0;
}
