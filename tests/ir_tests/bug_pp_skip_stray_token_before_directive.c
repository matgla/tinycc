/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* In a skipped #if group a '/' or '\' that is not a comment or a line splice
 * is a token: a '#else' after it on the same line is no directive.  The skip
 * loop left "start of line" set after both, so the '#else' ended the group. */
#include <stdio.h>

__attribute__((noinline)) int f(void)
{
  int r = 1;
#if 0
  / #else
  r = 2;
#endif
  return r;
}

__attribute__((noinline)) int g(void)
{
  int r = 1;
#if 0
  \ #else
  r = 2;
#endif
  return r;
}

__attribute__((noinline)) int h(void)
{
  int r = 1;
#if 0
  /* a comment is blank */ #else
  r = 3;
#endif
  return r;
}

__attribute__((noinline)) int k(void)
{
  int r = 1;
#if 0
  r = 2;
  /\
/ line comment
#else
  r = 4;
#endif
  return r;
}

int main(void)
{
  printf("%d %d %d %d\n", f(), g(), h(), k());
  return 0;
}
