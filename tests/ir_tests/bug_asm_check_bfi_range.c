/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* bfi/sbfx/ubfx: the field must lie in the register (width #33 wrapped to #1). */
void f(void)
{
  __asm__ volatile("bfi r0, r1, #30, #8");
}

int main(void)
{
  return 0;
}
