/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A 64-bit operation in a prototype's array bound (`int a[n + 1LL]`) stops with "vstack leak" */
void p(int n, int a[n + 1LL]);
#include <stdio.h>
void p(int n, int a[n + 1LL])
{
  a[n] = n;
}
void q(long long n, int a[n * 2LL + 1], int b[n - 1LL]);
int main(void)
{
  int a[4] = {0};
  p(3, a);
  printf("%d\n", a[3]);
  return 0;
}
