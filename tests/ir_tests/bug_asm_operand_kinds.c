/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* asm: operand fields taken from whatever the operand was.  An immediate's low
 * byte named a register, pc/sp in a DSP field picked another instruction, and a
 * vmov suffix that did not fit the registers was dropped. */
#include <stdio.h>

#if defined BAD_MLA
void f(void)
{
  __asm__ volatile("mla r0, r1, r2, #5");
}
#elif defined BAD_DSP
void f(void)
{
  __asm__ volatile("sxtab16 r0, pc, r1");
}
#elif defined BAD_UDF
void f(void)
{
  __asm__ volatile("udf #65536");
}
#elif defined BAD_VMOV64
void f(void)
{
  __asm__ volatile("vmov.f64 s0, s1");
}
#elif defined BAD_VMOV32
void f(void)
{
  __asm__ volatile("vmov.f32 d0, d1");
}
#elif defined BAD_VMOV16
void f(void)
{
  __asm__ volatile("vmov.f16 s0, s1");
}
#elif defined BAD_VMRS_SP
void f(void)
{
  __asm__ volatile("vmrs sp, fpscr");
}
#elif defined OK
__attribute__((noinline)) int lt(float a, float b)
{
  int r;
  __asm__ volatile("vmov.f32 s0, %1\n\t"
                   "vmov.32 s1, %2\n\t"
                   "vcmp.f32 s0, s1\n\t"
                   "vmrs APSR_nzcv, fpscr\n\t"
                   "ite mi\n\t"
                   "movmi %0, #1\n\t"
                   "movpl %0, #0"
                   : "=r"(r)
                   : "r"(a), "r"(b)
                   : "cc", "s0", "s1");
  return r;
}

int main(void)
{
  int m;
  __asm__("mla %0, %1, %2, %3" : "=r"(m) : "r"(3), "r"(4), "r"(5));
  printf("%d %d %d\n", lt(-1.0f, 2.0f), lt(3.0f, 2.0f), m);
  return 0;
}
#endif
