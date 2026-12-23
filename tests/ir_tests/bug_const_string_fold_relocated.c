/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* String folds read the addend of a relocated pointer field as its bytes. */
#include <stdio.h>
#include <string.h>
char one = 1; /* keeps &two's low byte off zero */
char two = 2;
struct S { char *p; int zero; };
static const struct S s = { &two, 0 };
__attribute__((noinline)) int first(const void *p) { return *(const unsigned char *)p; }
__attribute__((noinline)) int f(void) { return memcmp(&s, "", 1) == 0; }
__attribute__((noinline)) int g(void) { return strlen((const char *)&s) == 0; }
__attribute__((noinline)) int h(void) { return memchr(&s, 0, 1) != 0; }
int main(void)
{
  int b = first(&s) == 0;
  int a = f();
  int c = g();
  int d = h();
  printf("%d %d %d\n", a == b, c == b, d == b);
  return 0;
}
