/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* pkhbt with a missing operand read stack garbage. */
void f(void)
{
  __asm__ volatile("pkhbt r0, r1");
}

int main(void)
{
  return 0;
}
