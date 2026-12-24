/*
 *  TCC Tests - _Complex argument read from a constant-initialised aggregate
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A _Complex member of a constant-initialised local struct/union handed to a
 * call reached the callee with its imaginary half lost at -O1 and above:
 * symref_prop rewrote the deref onto the folded .data copy and dropped the
 * operand's is_complex, so the call lowered it as one scalar. */
#include <stdio.h>

typedef union {
  double _Complex as_complex;
  struct {
    double real;
    double imag;
  } as_parts;
} Box;

typedef struct {
  int tag;
  double _Complex z;
} Pair;

typedef union {
  float _Complex as_complex;
  float parts[2];
} FBox;

typedef struct {
  long double _Complex z;
} LBox;

__attribute__((noinline)) void take(double _Complex v) {
  printf("d %f %f\n", __real__ v, __imag__ v);
}

__attribute__((noinline)) void takef(float _Complex v) {
  printf("f %f %f\n", (double)__real__ v, (double)__imag__ v);
}

__attribute__((noinline)) void takel(long double _Complex v) {
  printf("l %f %f\n", (double)__real__ v, (double)__imag__ v);
}

__attribute__((noinline)) void take2(int a, double _Complex v, int b) {
  printf("2 %d %f %f %d\n", a, __real__ v, __imag__ v, b);
}

__attribute__((noinline)) double runtime(double x) { return x; }

int main(void) {
  Box u = {.as_complex = __builtin_complex(1.0, -__builtin_inf())};
  printf("stored %f %f\n", u.as_parts.real, u.as_parts.imag);
  take(u.as_complex);

  Pair p = {7, __builtin_complex(2.5, -3.5)};
  take(p.z);
  take2(p.tag, p.z, 9);

  FBox f = {.as_complex = __builtin_complex(4.0f, 5.0f)};
  takef(f.as_complex);

  LBox l = {__builtin_complex(6.0L, -7.0L)};
  takel(l.z);

  Box r;
  r.as_parts.real = runtime(8.0);
  r.as_parts.imag = runtime(9.0);
  take(r.as_complex);

  double _Complex plain = __builtin_complex(10.0, 11.0);
  take(plain);
  take(__builtin_complex(12.0, 13.0));
  takef(__builtin_complex(14.0f, -15.0f));
  takel(__builtin_complex(16.0L, -17.0L));
  return 0;
}
