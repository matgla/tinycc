/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A register output of an inline asm to a bit-field of a big-endian
 * scalar_storage_order struct used the little-endian layout: only a whole
 * member was redirected through a native-order temporary
 * (asm_output_needs_swap). */
#include <stdio.h>

#define BE __attribute__((scalar_storage_order("big-endian")))
struct BE be { int x; unsigned short h; unsigned bits : 12; signed s : 5; _Bool b : 1; };
struct BE bw { unsigned a : 3, w : 17, z : 12; unsigned short q : 9, r : 7; };
struct le { unsigned a : 3, w : 17, z : 12; };

struct be g = {1, 0x0a0b, 0x123, -3, 0};
struct bw w = {5, 0x1abcd, 0x7ef, 0x155, 0x2a};
struct le l = {5, 0x1abcd, 0x7ef};

#define ADD(lv, n) __asm__("adds %0, %0, %1" : "+r"(lv) : "r"(n) : "cc")
#define MOV(lv, v) __asm__("mov %0, %1" : "=r"(lv) : "r"(v))
#define NI __attribute__((noinline))

NI void pg(const char *n) { printf("%s %x %x %x %d %d\n", n, g.x, g.h, g.bits, g.s, g.b); }
NI void pw(const char *n) { printf("%s %x %x %x %x %x\n", n, w.a, w.w, w.z, w.q, w.r); }
NI void through(struct bw *p, int k) { ADD(p->w, k); MOV(p->r, p->q); }

NI int edge(struct bw *p, int k)
{
  __asm__ goto("adds %0, %0, #1\n cmp %1, #0\n beq %l[zero]" : "+r"(p->z) : "r"(k) : "cc" : zero);
  return 1;
zero:
  return 0;
}

int main(void)
{
  ADD(g.bits, 1);
  pg("rw");
  MOV(g.s, 7);
  pg("signed");
  MOV(g.b, 1);
  pg("bool");
  ADD(g.h, 1);
  pg("whole");
  ADD(w.w, 1);
  pw("wide");
  MOV(w.q, 0x3ff);
  pw("cut");
  through(&w, 0x10);
  pw("through");
  printf("%d %d\n", edge(&w, 0), edge(&w, 1));
  pw("goto");
  struct bw v = w;
  MOV(v.a, 2);
  printf("local %x %x\n", v.a, v.w);
  ADD(l.w, 1);
  printf("little %x %x %x\n", l.a, l.w, l.z);
  return 0;
}
