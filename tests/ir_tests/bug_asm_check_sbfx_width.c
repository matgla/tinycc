/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* sbfx width 33 was masked to 1 in the 5-bit field. */
void f(void)
{
  __asm__ volatile("sbfx r0, r1, #0, #33");
}

int main(void)
{
  return 0;
}
