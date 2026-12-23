/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `int (*)[n]` and `int (*)[3]` are compatible (C 6.7.6.2p6); tcc refused the
 * redeclaration and warned on the assignment. */
#include <stdio.h>
void say(int n, int (*a)[n]);
void say(int n, int (*a)[3])
{
  printf("%d %d\n", n, (*a)[2]);
}
void say2(int n, int a[][n])
{
  printf("%d %d\n", n, a[0][1]);
}
void (*fp)(int, int (*)[3]) = say;
void (*fp2)(int, int (*)[3]) = say2;

int main(void)
{
  int m[1][3] = {{4, 5, 6}};
  fp(3, m);
  fp2(3, m);
  return 0;
}
