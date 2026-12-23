/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* An error in an asm statement's text was reported at the line of the function's
 * closing brace, where the parser was when the text got assembled. */
#include <stdio.h>

#if defined BAD
int f(int x)
{
  __asm__ volatile("frobnicate r0, r1");
  x++;
  x *= 3;
  return x;
}
#elif defined OK
int main(void)
{
  printf("ok\n");
  return 0;
}
#endif
