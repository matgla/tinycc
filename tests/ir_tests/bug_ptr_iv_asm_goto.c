/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ptr_iv_exit_subst: an asm goto in the loop is another way out of it. */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
__attribute__((noinline)) int f(int k) {
  int a[16]; int *p = a; int i = 0;
  do {
#ifdef __TINYC__
    asm goto("cmp %0, #0\n\tbne %l[out]" : : "r"(i == k) : "cc" : out);
#else
    asm goto("test %0, %0\n\tjne %l[out]" : : "r"(i == k) : "cc" : out);
#endif
    p++;
    i++;
  } while (i < 10);
out:
  return (int)(p - a);
}
int main(void) { printf("%d\n", f(3)); printf("%d\n", f(30)); return 0; }
#undef f
#undef main

int main(void) {
  main_0();
  return 0;
}
