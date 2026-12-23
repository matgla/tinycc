/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A second typedef of a different struct with the same layout was silently
 * dropped.  Fix: kind, tags and field names must agree too. */
#include <stdio.h>

#if defined BAD_TAG
struct A
{
  int a;
};
struct B
{
  int a;
};
typedef struct A T;
typedef struct B T;
#elif defined BAD_NAME
typedef struct
{
  int a;
} T;
typedef struct
{
  int b;
} T;
#elif defined BAD_KIND
typedef struct
{
  int a;
} T;
typedef union
{
  int a;
} T;
#elif defined OK
struct A
{
  int a;
};
typedef struct A T;
typedef struct A T;
int main(void)
{
  T x = {1};
  printf("%d\n", x.a);
  return 0;
}
#endif
