/*
 *  TCC IR - a wide read is not answered by a narrower byte store at its address
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:load_cse tracked a STORE_INDEXED by the btype of its dest -- the fused
 * address operand, always INT32 -- so `u.b[2] = k` was recorded as a 4-byte
 * store and the 16-bit read u.h[1] was answered with UBFX of the stored byte:
 * 255 instead of 0x11ff.  A slot entry now carries the stored value's width,
 * as codegen's STRB/STRH/STR selection does; a read wider than the store is
 * an overlap and stays a real load.  The exact-width reads below keep the
 * narrow-store forwarding paths covered. */
#include <stdio.h>

typedef unsigned char u8;
typedef unsigned short u16;

#define U union { int w; u8 b[4]; u16 h[2]; } u

/* the report's reproducer: byte store at b[2], 16-bit read of h[1] */
__attribute__((noinline)) int wide_after_byte(int k)
{
  U;
  u.w = 0x11223344;
  u.b[2] = (u8)k;
  return u.h[1];
}

/* the read straddles the byte store: neither byte is fully covered */
__attribute__((noinline)) int straddling_byte(int k)
{
  U;
  u.w = 0x11223344;
  u.b[1] = (u8)k;
  return u.h[0];
}

/* exact-width read of the stored byte: still forwarded */
__attribute__((noinline)) int byte_after_byte(int k)
{
  U;
  u.w = 0x11223344;
  u.b[2] = (u8)k;
  return u.b[2];
}

/* word read after the byte store: real load, byte merged in */
__attribute__((noinline)) int word_after_byte(int k)
{
  U;
  u.w = 0x11223344;
  u.b[2] = (u8)k;
  return u.w;
}

/* same-width indexed store and read: still forwarded */
__attribute__((noinline)) int half_after_half(int k)
{
  U;
  u.w = 0x11223344;
  u.h[1] = (u16)k;
  return u.h[1];
}

/* byte store through a computed pointer, then the 16-bit read */
__attribute__((noinline)) int wide_after_byte_ptr(int k)
{
  U;
  u.w = 0x11223344;
  *(u.b + 2) = (u8)k;
  return u.h[1];
}

int main(void)
{
  printf("%d\n", wide_after_byte(255));    /* 0x11ff */
  printf("%d\n", straddling_byte(0xff));   /* 0xff44 */
  printf("%d\n", byte_after_byte(255));    /* 0xff   */
  printf("%d\n", word_after_byte(255));    /* 0x11ff3344 */
  printf("%d\n", half_after_half(0x1234)); /* 0x1234 */
  printf("%d\n", wide_after_byte_ptr(255)); /* 0x11ff */
  return 0;
}
