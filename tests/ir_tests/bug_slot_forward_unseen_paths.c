/*
 *  TCC IR - Stores the retired sl_forward carried too far
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

/* Reads of a frame slot that must not take the value one store left: another
 * path, a part of the slot written again, or a value wider than the slot. */

#include <stdint.h>
#include <stdio.h>

#define NI __attribute__((noinline))

/* `top` is also reached by the computed goto. */
NI int by_label(int n, int k)
{
  static void *t[] = {&&top, &&out};
  int a[4];
  int s = 0, i = 0;
  a[0] = 5;
  a[1] = 1;
  a[2] = 2;
  a[3] = 3;
top:
  s += a[0];
  a[0] = 7;
  i++;
  goto *t[i >= n];
out:
  return s + a[k & 3];
}

/* The second store lands in the middle of the first. */
NI double high_word(double a)
{
  union { double d; unsigned w[2]; } u;
  u.d = a;
  u.w[1] += 0x00100000u;
  return u.d;
}

NI float top_byte(float a)
{
  union { float f; unsigned char b[4]; } u;
  u.f = a;
  u.b[3] ^= 0x80;
  return u.f;
}

/* Each arm gives the pointer another object. */
NI int either_array(int c)
{
  int x[2], y[2];
  x[0] = 1; y[0] = 2; x[1] = 3; y[1] = 4;
  *(c ? &x[0] : &y[0]) = 9;
  return x[0] * 1000 + y[0] * 100 + x[1] * 10 + y[1];
}

NI long long either_element(long long a, long long b, int c)
{
  long long x[2];
  x[0] = a;
  x[1] = b;
  *(c ? &x[1] : &x[0]) = 77;
  return x[0] * 100 + x[1];
}

/* Only the low byte of X is in the slot. */
struct S { signed char a; int e; };
NI void sink(struct S *p) { p->e += 1; }
NI int narrow_test(int x)
{
  struct S s;
  s.a = x;
  s.e = 0;
  int r = 0;
  if (s.a)
    r = 5;
  sink(&s);
  return r + s.e;
}

/* The halfword's value is read in full behind the jump. */
struct H { uint8_t a; uint16_t b; };
NI int narrow_const(int gate, int cond, int c2, struct H *out)
{
  struct H s;
  int v = 0;
  int res = 0;
  if (!gate)
    return -1;
  if (cond)
  {
    s.b = 0x12345;
    v = s.b;
    out->b = v | 2;
    if (c2)
      goto use_v;
    res = 1;
  }
  else
    res = 2;
  return res;
use_v:
  return v;
}

/* Byte stores read back as bytes: sign and width come from the read. */
NI int bytes_back(int x)
{
  union { signed char s[4]; unsigned char u[4]; short h[2]; } u;
  u.s[0] = x;
  u.s[1] = x >> 4;
  u.h[1] = x;
  return u.u[0] * 1000 + u.s[1] + u.u[2];
}

int main(void)
{
  struct H h = {0, 0};
  printf("%d\n", by_label(3, 1));
  printf("%d %d\n", (int)high_word(2.5), (int)top_byte(3.0f));
  printf("%d %d\n", either_array(0), either_array(1));
  printf("%lld %lld\n", either_element(1, 2, 1), either_element(1, 2, 0));
  printf("%d %d %d\n", narrow_test(0), narrow_test(256), narrow_test(1));
  const int whole = narrow_const(1, 1, 1, &h);
  printf("%d %d\n", whole, h.b);
  printf("%d %d\n", bytes_back(0x9f3), bytes_back(0x7f));
  return 0;
}
