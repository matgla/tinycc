/* gcc's predefined type macros that tcc lacked: __UINT64_TYPE__, the FAST
 * family, __SIG_ATOMIC_TYPE__, __CHAR16_TYPE__, __CHAR32_TYPE__ (values of
 * arm-none-eabi-gcc; docs/bugs/predefined-type-macros-missing.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

#define SHOW(T) printf("%s %u %d\n", #T, (unsigned)sizeof(T), (T)-1 < (T)0)

int main(void)
{
  SHOW(__UINT64_TYPE__);
  SHOW(__INT_FAST8_TYPE__);
  SHOW(__INT_FAST16_TYPE__);
  SHOW(__INT_FAST32_TYPE__);
  SHOW(__INT_FAST64_TYPE__);
  SHOW(__UINT_FAST8_TYPE__);
  SHOW(__UINT_FAST16_TYPE__);
  SHOW(__UINT_FAST32_TYPE__);
  SHOW(__UINT_FAST64_TYPE__);
  SHOW(__SIG_ATOMIC_TYPE__);
  SHOW(__CHAR16_TYPE__);
  SHOW(__CHAR32_TYPE__);
  __UINT64_TYPE__ big = 20862985922;
  printf("%llu\n", (unsigned long long)big);
  return 0;
}
