/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* frame_rpo ignores the targets of `asm goto`: frame_colour shares bytes of two objects that are live together */
#include <stdio.h>
#if defined(__x86_64__)
#define JMP(l) __asm__ goto("jmp %l0" :::: l)
#define JNZ(c,l) __asm__ goto("test %0,%0\n\tjnz %l1" :: "r"(c) :"cc": l)
#else
#define JMP(l) __asm__ goto("b %l0" :::: l)
#define JNZ(c,l) __asm__ goto("cmp %0, #0\n\tbne %l1" :: "r"(c) :"cc": l)
#endif
__attribute__((noinline)) int f(int n, int k)
{
  int total = 0;
  int i = 0;
  int a[4];
  a[0]=n; a[1]=n+1; a[2]=n+2; a[3]=n+3;
  goto start;
back:
  total += a[i & 3];
  i++;
start:
  {
    int b[4];
    b[0]=k; b[1]=k+1; b[2]=k+2; b[3]=k+3;
    total += b[i & 3];
  }
  if (i < 4) { JNZ(1, back); }
  return total;
}
int main(void){ printf("%d\n", f(10, 100)); printf("%d\n", f(3, 7)); return 0; }
