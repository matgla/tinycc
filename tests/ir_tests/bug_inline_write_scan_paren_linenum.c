/*
 *  TCC Tests - always_inline constant argument: writes the body hides
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* An always_inline call with a constant argument substitutes the constant for
 * an inline-asm operand naming the parameter -- unless the body writes it.
 * inline_body_writes_ident (and nested_capture_is_read_only) looked one token
 * either side of the name, so `(x) = 7`, `++(x)`, `&(x)` and a statement split
 * over lines (`x` newline `= 7`, line-number markers between the tokens) were
 * missed, and the asm read the argument instead of the new value. */
#include <stdio.h>

#if defined(__arm__)
#define ASM_READ(r, x) __asm__ volatile("mov %0, %1" : "=r"(r) : "r"(x))
#else
#define ASM_READ(r, x) ((r) = (x))
#endif

#define INL static inline __attribute__((always_inline)) int

INL w_assign(int x) { int r; (x) = 7; ASM_READ(r, x); return r; }
INL w_ctrl(int x) { int r; ASM_READ(r, x); return r; }
INL w_inc(int x) { int r; ++(x); ASM_READ(r, x); return r; }
INL w_addr(int x) { int r; int *p = &(x); *p = 3; ASM_READ(r, x); return r; }
INL w_assign2(int x) { int r; ((x)) = 9; ASM_READ(r, x); return r; }
INL w_postinc(int x) { int r; (x)++; ASM_READ(r, x); return r; }

INL w_assign_nl(int x)
{
  int r;
  x
  = 7;
  ASM_READ(r, x);
  return r;
}
INL w_inc_nl(int x)
{
  int r;
  ++
  x;
  ASM_READ(r, x);
  return r;
}
INL w_postinc_nl(int x)
{
  int r;
  x
  ++;
  ASM_READ(r, x);
  return r;
}
INL w_addr_nl(int x)
{
  int r;
  int *p = &
  x;
  *p = 33;
  ASM_READ(r, x);
  return r;
}

int main(void)
{
  printf("%d %d %d %d\n", w_assign(1), w_ctrl(5), w_inc(8), w_addr(2));
  printf("%d %d\n", w_assign2(4), w_postinc(6));
  printf("%d %d %d %d\n", w_assign_nl(1), w_inc_nl(8), w_postinc_nl(3), w_addr_nl(2));
  return 0;
}
