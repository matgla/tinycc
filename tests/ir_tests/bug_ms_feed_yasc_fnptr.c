/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `ms_feed` misclassifies yasc pointer qualifiers (`view`, `?`) and `@attr(...)` struct fields as methods */
#pragma yasc
#include <stdio.h>

static int gv = 11;
static int *view fn(int *p) { return p; }

struct S {
  int *view (*fp)(int *p);
  int *?view (*mp)(int *p);
  @deprecated("old") int old;
};

int main(void)
{
  struct S s = { fn, 0, 0 };
  printf("%d\n", *s.fp(&gv));
  return 0;
}
