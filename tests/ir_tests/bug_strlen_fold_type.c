/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A folded strlen("..") was an int, not size_t. */
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f(void) { return strlen("ab") - 3 > 0; }
__attribute__((noinline)) int g(void) { return (strlen("abc") - 5) / 2 > 100; }
int main(void)
{
  printf("%d %d\n", f(), g());
  printf("%d %d\n", (int)(sizeof(strlen("abcd")) == sizeof(size_t)), strcmp("a", "b") < 0);
  return 0;
}
