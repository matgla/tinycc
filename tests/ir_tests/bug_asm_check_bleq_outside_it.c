/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Thumb has no conditional bl; outside an IT block the condition was dropped (gas refuses). */
void f(void)
{
  __asm__ volatile("cmp r0, #1\n\tbleq 1f\n1:");
}

int main(void)
{
  return 0;
}
