/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A SELECT of the two calls' arguments read the one behind a pointer on the path
 * that never reads it (a fault here, an extra volatile read otherwise). */
#include <stdio.h>
#define REG (*(volatile int *)0xA0000000)
__attribute__((noinline)) void f(int v)
{
  printf("f%d\n", v);
}
__attribute__((noinline)) void t(int c)
{
  if (c > 5)
    f(REG);
  else
    f(1);
}
int main(void)
{
  for (int i = 0; i < 4; i++)
    t(i);
  puts("done");
  return 0;
}
