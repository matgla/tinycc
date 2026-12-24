/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* cpsid/cpsie flags: every letter is a flag; `cpsid foo` assembled as `cpsid f`. */
void f(void)
{
  __asm__ volatile("cpsid foo");
}

int main(void)
{
  return 0;
}
