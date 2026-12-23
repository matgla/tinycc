/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A captured array decayed at once: sizeof and & saw a pointer. */
#include <stdio.h>
__attribute__((noinline)) void outer(int i)
{
  int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
  void in(void)
  {
    int *p = a;
    int (*pa)[8] = &a;
    printf("%d %d %d\n", (int)sizeof(a), (int)(sizeof(a) / sizeof(a[0])), a[i]);
    printf("%d %d %d\n", p[7], (*pa)[1], (int)sizeof(m[0]));
    a[i] = 40;
    m[1][i] = 50;
    printf("%d %d %d\n", *(a + i), m[1][2], m[i - 1][0]);
  }
  in();
  printf("%d\n", a[i]);
}
int main(void)
{
  outer(2);
  return 0;
}
