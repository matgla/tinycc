/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* .global with a token that is not an identifier (a number:
 * `$g` is a name): get_asm_sym ran global_identifier_push on a punctuation
 * token and crashed.  It is now a diagnostic. */
__asm__(".global 12");

int main(void)
{
  return 0;
}
