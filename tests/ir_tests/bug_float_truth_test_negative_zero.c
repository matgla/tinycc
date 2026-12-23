/*
 *  TCC Tests - floating condition without a comparison: -0.0 is false
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* tcc_ir_codegen_test_gen emitted TEST_ZERO (an integer test of the raw
 * bits) for a floating operand, and tested a constant by its bit pattern, so
 * -0.0 (sign bit set) was true in `if (x)`, `while (x)`, `for (;x;)`.  A
 * floating operand is compared by value (`x != 0`) instead: -0.0 is false,
 * NaN is true. */
#include <stdio.h>

__attribute__((noinline)) int fd(double a)
{
  if (a)
    return 1;
  return -1;
}
__attribute__((noinline)) int ff(float a)
{
  if (a)
    return 1;
  return -1;
}
__attribute__((noinline)) int wd(double a)
{
  int n = 0;
  while (a)
  {
    n++;
    a = 0.0;
  }
  return n;
}
__attribute__((noinline)) int fr(float a)
{
  int n = 0;
  for (; a;)
  {
    n++;
    a = 0.0f;
  }
  return n;
}
__attribute__((noinline)) int ad(double a, int b) { return a && b; }
__attribute__((noinline)) int od(double a, int b) { return a || b; }
__attribute__((noinline)) int cd(double a) { return a ? 5 : 6; }
__attribute__((noinline)) int nd(double a) { return !a; }

__attribute__((noinline)) int g(int x)
{
  int r = 0;
  if (-0.0)
    r += 1;
  if (-0.0f)
    r += 2;
  while (-0.0)
  {
    r += 4;
    break;
  }
  for (; -0.0f;)
  {
    r += 8;
    break;
  }
  if (0.5)
    r += 16;
  return r + x;
}

int main(void)
{
  volatile double nz = -0.0, pz = 0.0, one = 0.5, nan = __builtin_nan("");
  volatile float fnz = -0.0f, fpz = 0.0f, fone = 0.25f;
  printf("%d %d %d %d\n", fd(nz), fd(pz), fd(one), fd(nan));
  printf("%d %d %d\n", ff(fnz), ff(fpz), ff(fone));
  printf("%d %d %d\n", wd(nz), wd(pz), wd(one));
  printf("%d %d %d\n", fr(fnz), fr(fpz), fr(fone));
  printf("%d %d %d\n", ad(nz, 1), ad(one, 1), ad(nan, 1));
  printf("%d %d %d\n", od(nz, 0), od(one, 0), od(nan, 0));
  printf("%d %d %d\n", cd(nz), cd(one), cd(nan));
  printf("%d %d\n", nd(nz), nd(one));
  printf("%d\n", g(0));
  return 0;
}
