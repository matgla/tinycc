/* 10000 struct definitions nested in struct members (as gcc's
 * gcc.c-torture/compile/limits-structnest.c): tcc used ~2.3 KB of stack per
 * level and died between 3000 and 4000 levels with an 8 MiB stack
 * (docs/bugs/struct-nesting-overflows-stack.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

#define O1 struct { int a;
#define O10 O1 O1 O1 O1 O1 O1 O1 O1 O1 O1
#define O100 O10 O10 O10 O10 O10 O10 O10 O10 O10 O10
#define O1000 O100 O100 O100 O100 O100 O100 O100 O100 O100 O100
#define O10000 O1000 O1000 O1000 O1000 O1000 O1000 O1000 O1000 O1000 O1000
#define C1 } x;
#define C10 C1 C1 C1 C1 C1 C1 C1 C1 C1 C1
#define C100 C10 C10 C10 C10 C10 C10 C10 C10 C10 C10
#define C1000 C100 C100 C100 C100 C100 C100 C100 C100 C100 C100
#define C10000 C1000 C1000 C1000 C1000 C1000 C1000 C1000 C1000 C1000 C1000

struct top { O10000 int z; C10000 } t;

int main(void)
{
  t.x.x.x.a = 7;
  printf("%u %d\n", (unsigned)sizeof t, t.x.x.x.a);
  return 0;
}
