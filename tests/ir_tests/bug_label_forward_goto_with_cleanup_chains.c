/*
 *  TCC Tests - a label with both cleanup chains and a plain forward goto
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A forward goto made where no cleanup is pending chains through the label's
 * own jnext; one made inside a cleanup scope gets a chain of its own (the
 * label's next list).  Defining the label patched the second kind and, when
 * there was one, never the first: `goto fwd` for n > 5 jumped to the very
 * next instruction and ran both blocks (-O1 and up: a branch to itself). */
#include <stdio.h>

static void cl(int *p) { printf("cl%d\n", *p); }

__attribute__((noinline)) int f(int n)
{
  int r = 0;
  if (n > 5)
    goto fwd;
  {
    int a __attribute__((cleanup(cl))) = 1;
    {
      int b __attribute__((cleanup(cl))) = 2;
      if (n == 0)
        goto fwd;
      r += 1;
    }
    r += 2;
  }
fwd:
  return r;
}

int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  printf("%d\n", f(6));
  return 0;
}
