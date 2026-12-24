/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The output stubs of an `asm goto' were laid out with Arm's `b' for every
   target: "unknown opcode 'b'" on x86_64. */
#include <stdio.h>
#ifdef __x86_64__
#define SET_AND_BRANCH "movl $3, %0\n\ttestl %1, %1\n\tjnz %l[out]"
#define PICK "movl $4, %0\n\tcmpl $1, %1\n\tje %l[one]\n\tmovl $5, %0\n\tcmpl $2, %1\n\tje %l[two]\n\tmovl $6, %0"
#else
#define SET_AND_BRANCH "movs %0, #3\n\tcmp %1, #0\n\tbne %l[out]"
#define PICK "movs %0, #4\n\tcmp %1, #1\n\tbeq %l[one]\n\tmovs %0, #5\n\tcmp %1, #2\n\tbeq %l[two]\n\tmovs %0, #6"
#endif
__attribute__((noinline)) int f(int t)
{
  int x;
  __asm__ goto(SET_AND_BRANCH : "=&r"(x) : "r"(t) : "cc" : out);
  return x + 10;
out:
  return x;
}
__attribute__((noinline)) int g(int t)
{
  int x;
  __asm__ goto(PICK : "=&r"(x) : "r"(t) : "cc" : one, two);
  return x;
one:
  return x * 10;
two:
  return x * 100;
}
int main(void)
{
  printf("%d %d %d %d %d\n", f(0), f(1), g(1), g(2), g(3));
  return 0;
}
