/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* cleanup(1): the argument is not an identifier; parse_attribute looked the
 * token up as a symbol and crashed.  gcc: "cleanup argument not an identifier". */
void f(void)
{
  int x __attribute__((cleanup(1))) = 0;
}

int main(void)
{
  f();
  return 0;
}
