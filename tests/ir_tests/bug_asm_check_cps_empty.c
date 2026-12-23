/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* a bare `cpsid` assembled as the UNPREDICTABLE 0xb670. */
void f(void)
{
  __asm__ volatile("cpsid");
}

int main(void)
{
  return 0;
}
