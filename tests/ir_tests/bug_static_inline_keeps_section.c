/*
 *  TCC Tests - a static inline function keeps its section attribute
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* define_global_function recorded a `static inline` body without the
 * __attribute__((section)) of its definition and emit_inline_functions
 * generated it into function_text_section, so an address-taken inline
 * function with section(".text.zz") landed in .text.  Its out-of-line body
 * sits next to a plain function of the same section now. */
#include <stdint.h>
#include <stdio.h>

__attribute__((section(".text.zz"), noinline)) static int anchor(int x) { return x + 1; }

/* code between the two in the order of definition: only the section keeps them together */
__attribute__((noinline)) int pad_fn(int x)
{
  volatile int a = x;
  a += 1; a += 2; a += 3; a += 4; a += 5; a += 6; a += 7; a += 8;
  a += 9; a += 10; a += 11; a += 12; a += 13; a += 14; a += 15; a += 16;
  a += 17; a += 18; a += 19; a += 20; a += 21; a += 22; a += 23; a += 24;
  a += 25; a += 26; a += 27; a += 28; a += 29; a += 30; a += 31; a += 32;
  return a;
}

static inline __attribute__((section(".text.zz"))) int helper_sec(int x) { return x + 7; }

static inline int helper_plain(int x) { return x + 9; }

typedef int (*fn_t)(int);

__attribute__((noinline)) int call_via(fn_t f, int x) { return f(x); }

int main(void)
{
  fn_t p1 = anchor;
  fn_t p2 = helper_sec;
  fn_t p3 = helper_plain;
  uintptr_t a1 = (uintptr_t)p1 & ~(uintptr_t)1;
  uintptr_t a2 = (uintptr_t)p2 & ~(uintptr_t)1;
  uintptr_t diff = a1 > a2 ? a1 - a2 : a2 - a1;
  printf("%d %d %d\n", call_via(p1, 10), call_via(p2, 10), call_via(p3, 10));
  printf("%d\n", diff < 64 ? 1 : 0);
  printf("%d\n", pad_fn(1));
  return 0;
}
