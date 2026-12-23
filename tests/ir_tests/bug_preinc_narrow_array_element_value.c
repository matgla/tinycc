/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ++x / --x on a narrow lvalue that lives in memory (an array element, a
 * captured variable) is the value converted to the operand's type: the saved
 * result was the promoted int, 256 instead of 0. */
#include <stdio.h>

int main(void)
{
  unsigned char uc[1] = {255};
  signed char sc[1] = {127};
  unsigned short us[1] = {65535};
  short ss[1] = {-32768};
  _Bool b[1] = {1};
  int r1 = ++uc[0];
  int r2 = ++sc[0];
  int r3 = ++us[0];
  int r4 = --ss[0];
  int r5 = --uc[0];
  printf("%d %d %d %d %d\n", r1, r2, r3, r4, r5);
  printf("%d %d %d %d\n", uc[0], sc[0], us[0], ss[0]);
  b[0] = 0;
  int r6 = --b[0];
  printf("%d %d\n", r6, (int)b[0]);
  return 0;
}
