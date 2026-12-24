/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* After `enum TAG` a ':' started the C23 underlying type whatever followed;
 * in a _Generic association and in an unnamed bit-field it belongs to the
 * enclosing syntax. */
#include <stdio.h>

enum E { A, B };
enum F : unsigned char { C = 200 };
enum G : short;

struct S
{
  int a : 3;
  enum E : 5;
  int b : 3;
};

int main(void)
{
  enum E e = B;
  struct S s = {1, 2};
  printf("%d\n", _Generic(e, enum E: 1, default: 3));
  printf("%d %d\n", (int)sizeof(struct S) >= 1, s.a + s.b);
  printf("%d %d\n", (int)sizeof(enum F), C);
  printf("%d\n", _Generic((enum F)0, enum F: 7, default: 9));
  return 0;
}
