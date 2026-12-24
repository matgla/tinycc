/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* __builtin_{add,sub,mul}_overflow yield _Bool, as in gcc and clang:
 * sizeof, _Generic and __typeof__ saw int. */
#include <stdio.h>

__attribute__((noinline)) void f(int a, int b)
{
  int r;
  int size = sizeof(__builtin_add_overflow(a, b, &r));
  int kind = _Generic(__builtin_mul_overflow(a, b, &r), _Bool: 1, int: 2, default: 3);
  __typeof__(__builtin_sub_overflow(a, b, &r)) flag = 0;
  flag = a;
  printf("%d %d %d\n", size, kind, (int)flag);
}

int main(void)
{
  f(2, 3);
  return 0;
}
