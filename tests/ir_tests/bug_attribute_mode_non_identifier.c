/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* mode(1): the \"not supported\" warning formatted the token with a NULL
 * CValue and crashed on a numeric token.  gcc ignores the attribute with a
 * warning; so does tcc now. */
#include <stdio.h>

int x __attribute__((mode(1)));

int main(void)
{
  x = 5;
  printf("%d\n", x);
  return 0;
}
