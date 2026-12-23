/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_header_dup moves the `asm goto` label of a loop's last statement past the copied header test */
#include <stdio.h>
#if defined(__x86_64__)
#define JMP(l) __asm__ goto("jmp %l0" :::: l)
#else
#define JMP(l) __asm__ goto("b %l0" :::: l)
#endif
__attribute__((noinline)) int f(const int *a, int n, int k)
{
  int s = 0, i = 0;
  while (i < n)
  {
    if (a[i] == k) { i++; JMP(end); }
    s += a[i];
    i++;
  end:;
  }
  return s;
}
int main(void)
{
  int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  printf("%d %d %d\n", f(a, 8, 4), f(a, 8, 8), f(a, 8, 99));
  return 0;
}
