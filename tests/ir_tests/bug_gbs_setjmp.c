/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* global_base_share keeps its base register across `__builtin_setjmp`, so stores after the second return go through a clobbered register */
#include <stdio.h>
void *buf[5];
int a, b, c;
volatile int cnt;
__attribute__((noinline)) void jmp(void) { __builtin_longjmp(buf, 1); }
__attribute__((noinline)) void f(void)
{
  a = 1;
  (void)__builtin_setjmp(buf);
  b = 2;
  c = cnt;
  if (cnt < 2) {
    cnt = cnt + 1;
    jmp();
  }
}
int main(void)
{
  f();
  printf("%d %d %d %d\n", a, b, c, cnt);
  return 0;
}
