/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The value of a statement expression kept an array type. */
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  char *p = ({ static char z[10]; z; });
  return (int)sizeof(({ char q[10]; q; })) + (int)sizeof(({ static char z[10]; z; })) + x + (p != 0);
}
__attribute__((noinline)) int g(void)
{
  int a[3] = {1, 2, 3};
  int *p = ({ a; });
  return (int)sizeof(({ int b[5]; b; })) + p[2] + ({ static char s[] = "hi"; s; })[1];
}
int main(void)
{
  printf("%d %d\n", f(1), g());
  return 0;
}
