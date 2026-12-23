/*
 *  TCC Tests - aligned(N) on a VLA member of a struct
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* struct_layout placed a VLA member by its element alignment only; the
 * member's aligned attribute (read for ordinary members, and by
 * vpush_vla_struct_offset for the offsets at run time) was not in the static
 * offset or the struct's alignment, so the tail padding was too small. */
#include <stdio.h>

__attribute__((noinline)) void g(int n)
{
  struct W
  {
    char c;
    char y[n] __attribute__((aligned(8)));
    char z;
  } w;
  printf("%d %d %d\n", (int)sizeof(w), (int)((char *)&w.y - (char *)&w), (int)((char *)&w.z - (char *)&w));
}

int main(void)
{
  g(3);
  g(1);
  return 0;
}
