/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssat with a missing operand read stack garbage. */
void f(void)
{
  __asm__ volatile("ssat r0, #8");
}

int main(void)
{
  return 0;
}
