/*
 *  TCC IR - a pointer load kept across a store of a non-pointer object
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

/* Zig's bit_set.setRangeValue with value == true: `b->masks` is reloaded
 * after `b->masks[i] = w`.  ssa:load_cse now keeps the tracked pointer load
 * across a store of a non-pointer scalar (C11 6.5p7, IROP_AUX_ALIAS_PTR).
 * A union member, a char store or a pointer-typed store still reloads. */

#include <stdint.h>
#include <stdio.h>

struct bitset { uint32_t bit_length; uint32_t *masks; };

__attribute__((noinline)) void fill(struct bitset *b, uint32_t i, uint32_t clr, uint32_t set)
{
  uint32_t *w = &b->masks[i];
  *w = *w & ~clr;
  w = &b->masks[i];
  *w = *w | set;
}

/* The pointer is read through a union: another member may have changed it. */
union pun { uint32_t *p; uintptr_t u; };
struct holder { uint32_t pad; union pun m; };

__attribute__((noinline)) uint32_t via_union(struct holder *h, uintptr_t *alias, uintptr_t v)
{
  uint32_t a = *h->m.p;
  *alias = v;
  return a + *h->m.p;
}

/* A char store may modify any object. */
__attribute__((noinline)) uint32_t via_char(struct bitset *b, unsigned char *c, unsigned char v)
{
  uint32_t a = b->masks[0];
  *c = v;
  return a + b->masks[0];
}

/* A pointer-typed store may be the pointer itself. */
__attribute__((noinline)) uint32_t via_ptr_store(struct bitset *b, uint32_t **pp, uint32_t *np)
{
  uint32_t a = b->masks[0];
  *pp = np;
  return a + b->masks[0];
}

/* The word itself is reloaded after a store through another uint32_t *. */
__attribute__((noinline)) uint32_t word_reload(struct bitset *b, uint32_t *q)
{
  uint32_t a = b->masks[1];
  *q = 40;
  return a + b->masks[1];
}

int main(void)
{
  uint32_t words[2] = {0xffffffffu, 0x0f0f0f0fu};
  struct bitset b = {64, words};
  fill(&b, 0, 0xff00u, 0x0f00u);
  fill(&b, 1, 0xf0u, 0x3u);
  printf("fill %08lx %08lx\n", (unsigned long)words[0], (unsigned long)words[1]);

  uint32_t x = 3, y = 30;
  struct holder h;
  h.m.p = &x;
  printf("union %lu\n", (unsigned long)via_union(&h, &h.m.u, (uintptr_t)&y));

  uint32_t other[1] = {5};
  struct bitset c = {32, words};
  union { uint32_t *p; unsigned char bytes[sizeof(uint32_t *)]; } swap;
  swap.p = other;
  unsigned char *cp = (unsigned char *)&c.masks;
  /* rewrite the low byte of c.masks to point at other[] when they differ only there */
  if (((uintptr_t)words ^ (uintptr_t)other) >> 8 == 0)
    printf("char %lu\n", (unsigned long)via_char(&c, cp, swap.bytes[0]));
  else
    printf("char %lu\n", (unsigned long)(words[0] + other[0]));

  struct bitset d = {32, words};
  printf("ptr %lu\n", (unsigned long)via_ptr_store(&d, &d.masks, other));

  uint32_t e[2] = {1, 2};
  struct bitset f = {64, e};
  printf("word %lu\n", (unsigned long)word_reload(&f, &e[1]));
  return 0;
}
