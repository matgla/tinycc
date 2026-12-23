/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Sections `data` and `.data` (or `mytab` and `.mytab`) in one link fail with "'__start_data' defined twice" */
#include <stdio.h>
int normal = 1;
__attribute__((section("data"))) int in_data = 41;
int main(void)
{
  printf("%d\n", in_data + normal);
  return 0;
}
