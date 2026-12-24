/* C23 7.16.1.4: va_start takes only the va_list; tcc's __builtin_va_start
 * required two arguments (docs/bugs/c23-va-start-one-argument.md).
 * Built with -std=c23 (TEST_FILE_CFLAGS).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdarg.h>
#include <stdio.h>

int sum(int n, ...)
{
  va_list ap;
  va_start(ap);
  int s = 0;
  while (n--)
    s += va_arg(ap, int);
  va_end(ap);
  return s;
}

long long pick(int k, ...)
{
  va_list ap;
  va_start(ap);
  long long v = 0;
  for (int i = 0; i <= k; i++)
    v = va_arg(ap, long long);
  va_end(ap);
  return v;
}

int main(void)
{
  printf("%d %lld\n", sum(3, 1, 2, 3), pick(2, 10LL, 20LL, 0x123456789LL));
  return 0;
}
