/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* asm: a number where a name is expected was read through get_tok_str and
 * crashed the compiler. */
#include <stdio.h>

#if defined BAD_IDENT
__asm__(".ident 5\n");
#elif defined BAD_SIZE
__asm__(".size 5\n");
#elif defined BAD_IT
void f(void)
{
  __asm__ volatile("ite 5");
}
#elif defined BAD_VMRS
void f(void)
{
  __asm__ volatile("vmrs r0, 5");
}
#elif defined BAD_VMSR
void f(void)
{
  __asm__ volatile("vmsr 5, r0");
}
#elif defined OK
int main(void)
{
  printf("ok\n");
  return 0;
}
#endif
