/*
 *  TCC Tests - a called-once function keeps its section attribute
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The called-once path moves a DeferredFunc into an InlineFunc and did not
 * carry its section.  When a reference the token scan did not count survives
 * (here the address taken inside a static inline body), the function was
 * emitted into .text instead of the named section. */
#include <stdint.h>
#include <stdio.h>

__attribute__((section(".text.zz"), noinline)) static int anchor(int x) { return x + 1; }

__attribute__((section(".text.zz"))) static int helper(int x) { return x + 7; }

typedef int (*F)(int);
static inline F get(void) { return helper; }

__attribute__((noinline)) int pad_fn(int x)
{
  volatile int a = x;
  a += 1; a += 2; a += 3; a += 4; a += 5; a += 6; a += 7; a += 8;
  a += 9; a += 10; a += 11; a += 12; a += 13; a += 14; a += 15; a += 16;
  a += 17; a += 18; a += 19; a += 20; a += 21; a += 22; a += 23; a += 24;
  a += 25; a += 26; a += 27; a += 28; a += 29; a += 30; a += 31; a += 32;
  return a;
}

__attribute__((noinline)) int run(int a) { return helper(a); }
__attribute__((noinline)) int q(int a) { return get()(a); }

int main(void)
{
  uintptr_t a1 = (uintptr_t)anchor & ~(uintptr_t)1;
  uintptr_t a2 = (uintptr_t)get() & ~(uintptr_t)1;
  uintptr_t diff = a1 > a2 ? a1 - a2 : a2 - a1;
  printf("%d %d\n", run(10), q(10));
  printf("%d\n", diff < 64 ? 1 : 0);
  printf("%d\n", pad_fn(1));
  return 0;
}
