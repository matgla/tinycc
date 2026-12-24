/* A floating constant suffixed f16 / bf16 has type _Float16 / __bf16
 * (C23 6.4.4.3); tccpp.c returned it as a float constant.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define KIND(x) _Generic((x), _Float16: 1, __bf16: 2, float: 3, double: 4, default: 5)
#define ONE_HALF 0.5f16
#define STR_(x) #x
#define STR(x) STR_(x)

static unsigned hbits(_Float16 h) { unsigned short u; memcpy(&u, &h, 2); return u; }
static unsigned bbits(__bf16 h) { unsigned short u; memcpy(&u, &h, 2); return u; }

static _Float16 g = 1.5f16;
static _Float16 neg = -2.0f16;
static __bf16 b = 3.0bf16;
static _Float16 arr[] = { 1.0f16, 0x1.8p1f16, 0.1f16 };
static float widened = 0.1f16;
static double dwide = 0.1F16;

/* Read back from the saved tokens of an inline body. */
static inline _Float16 scale(_Float16 x) { return x * 2.5f16 + ONE_HALF; }
static inline __bf16 bscale(__bf16 x) { return x * 2.0bf16; }

__attribute__((noinline)) static int take(int n, ...)
{
  va_list ap;
  int sum = 0;
  va_start(ap, n);
  for (int i = 0; i < n; i++)
    sum += (int)(va_arg(ap, _Float16) * 100);
  sum += va_arg(ap, int);
  va_end(ap);
  return sum;
}

int main(void)
{
  __auto_type deduced = 1.25f16;
  __typeof__(1.0bf16) bt = 7.0f;

  int nested(int k) { return (int)(k * 1.5f16); }

  printf("%d %d %d %d\n", (int)sizeof(1.0f16), (int)sizeof(1.0bf16), (int)sizeof(0x1p0f16), (int)sizeof(0x1p0bf16));
  printf("%d %d %d %d %d\n", KIND(1.0f16), KIND(1.0bf16), KIND(1.0f), KIND(1.0), KIND(-1.0f16));
  printf("%d %d %d\n", (int)sizeof deduced, (int)sizeof bt, (int)bt);
  printf("%04x %04x %04x\n", hbits(g), hbits(neg), bbits(b));
  printf("%04x %04x %04x\n", hbits(arr[0]), hbits(arr[1]), hbits(arr[2]));
  printf("%d %d\n", widened == (float)arr[2], dwide == (double)arr[2]);
  printf("%d\n", take(3, 1.0f16, 0.25f16, ONE_HALF, 1000));
  printf("%d %d %d\n", (int)(scale(2.0f16) * 10), (int)bscale(4.0bf16), nested(6));
  printf("%d %d %d\n", 1.0f16 < 2.0f16, 1.0f16 ? 1 : 0, !0.0f16);
  /* Rounded once, from the decimal: a trip through float lands on the tie. */
  printf("%04x %04x\n", hbits(1.000488282f16), hbits(1.00048828125f16));
  printf("%04x %04x\n", hbits(65504.0f16), hbits(1e6f16));
  printf("%s\n", STR(1.0f16));
  return 0;
}
