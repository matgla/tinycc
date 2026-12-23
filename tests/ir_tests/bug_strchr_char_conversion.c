/*
 *  TCC Tests - strchr/strrchr convert the search character to char
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* __tcc_strchr / __tcc_strrchr (lib/builtin.c) compared *s with the full int
 * c, so a c outside 0..255 never matched although (char)c does.  C converts c
 * to char first: strchr(s, 256) finds the terminator, strchr(s, 0x1FF)
 * finds 0xFF. */
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) int f1(const char *s, int c)
{
  const char *r = strchr(s, c);
  return r ? (int)(r - s) : -1;
}

__attribute__((noinline)) int f2(const char *s, int c)
{
  const char *r = strrchr(s, c);
  return r ? (int)(r - s) : -1;
}

int main(void)
{
  static const unsigned char buf[] = {'a', 0xFF, 'b', 0xFF, 0};
  const char *s = (const char *)buf;
  printf("%d\n", f1(s, 0x1FF));
  printf("%d\n", f1(s, 0x162));
  printf("%d\n", f1(s, 'b'));
  printf("%d\n", f1(s, 256));
  printf("%d\n", f1(s, 'z'));
  printf("%d\n", f2(s, 0x1FF));
  printf("%d\n", f2(s, 0x162));
  printf("%d\n", f2(s, 'a'));
  printf("%d\n", f2(s, 256));
  printf("%d\n", f2(s, 'z'));
  return 0;
}
