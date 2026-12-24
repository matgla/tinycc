/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `packed` written on a typedef is ignored by gcc and clang for a scalar or
 * an array: the typedef name carried it into every declaration naming it, so
 * struct members of that type were laid out packed.  A packed struct
 * (attribute on the struct itself) and a plain packed member keep working. */
#include <stdio.h>

typedef int PI __attribute__((packed));
__attribute__((packed)) typedef int PJ;
struct O
{
  char a;
  PI m;
  char b;
  PI n[2];
  PJ j;
};

typedef struct
{
  char c;
  int i;
} __attribute__((packed)) PS;

struct R
{
  char c;
  PS s;
  int __attribute__((packed)) p;
};

__attribute__((noinline)) int get(struct O *o)
{
  return o->m + o->n[1] + o->j;
}

int main(void)
{
  struct O o = {1, 1000, 2, {3, 4}, 5};
  printf("%d %d %d\n", (int)sizeof o, (int)_Alignof(struct O), get(&o));
  printf("%d %d\n", (int)sizeof(PS), (int)sizeof(struct R));
  return 0;
}
