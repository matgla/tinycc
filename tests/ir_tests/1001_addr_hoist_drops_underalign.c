/*
 *  TCC Tests - the address hoists keep IROP_AUX_UNDERALIGN on rewritten operands
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ssa:global_addr_hoist, ssa:local_addr_cse and ssa:loop_addr_hoist replaced a
 * global symbol operand with a hoisted pointer temp but dropped the operand's
 * access marks (orig.aux), so a packed _Complex member passed by value lost
 * its IROP_AUX_UNDERALIGN hint: codegen trusted the natural alignment and
 * emitted LDRD/LDMIA at an unaligned address, faulting at -O1/-O2/-Os.  The
 * rewrites now carry the original marks over to the temp operand. */
#include <complex.h>
#include <stdio.h>

/* Report reproducer 2 (docs/bugs/global-addr-hoist-drops-underalign.md):
 * ssa:local_addr_cse (fl/fl2) and ssa:loop_addr_hoist (f/f2).  Both need
 * &g itself unaligned (they take only dereferences with addend 0), so a char
 * stands in front of it.  The globals must stay in this order and at the top
 * of the file: the byte layout is what unaligns them. */
struct __attribute__((packed)) P { _Complex int z; char pad; };
char c0 = 1;
struct P g = { 3 + 4i, 1 };
char c1 = 2;
struct P h = { 5 + 6i, 1 };
__attribute__((noinline)) int sink2(_Complex int a, _Complex int b)
{ return __real__ a + 10 * __imag__ a + 100 * __real__ b + 1000 * __imag__ b; }
__attribute__((noinline)) int sink(_Complex int a) { return __real__ a + 10 * __imag__ a; }
/* ssa:loop_addr_hoist */
__attribute__((noinline)) int f(int n) { int s = 0; for (int i = 0; i < n; i++) { s += sink(g.z); g.z += 1; } return s; }
__attribute__((noinline)) int f2(int n) { int s = 0; for (int i = 0; i < n; i++) { s += sink(h.z); h.z += 1; } return s; }
/* ssa:local_addr_cse */
__attribute__((noinline)) int fl(void) { return sink2(g.z, g.z); }
__attribute__((noinline)) int fl2(void) { return sink2(h.z, h.z); }

/* Report reproducer 1: ssa:global_addr_hoist, _Complex int (LDRD pair). */
struct __attribute__((packed)) P1 { char pad; _Complex int z; } gp1 = { 1, 3 + 4i };
__attribute__((noinline)) int sink1(_Complex int z) { return __real__ z + __imag__ z; }
__attribute__((noinline)) void bump1(void) { gp1.z += 1 + 2i; }
__attribute__((noinline)) int f1(void) {
  int s = 0;
  s += sink1(gp1.z); bump1();
  s += sink1(gp1.z); bump1();
  s += sink1(gp1.z); bump1();
  s += sink1(gp1.z); bump1();
  s += sink1(gp1.z); bump1();
  s += sink1(gp1.z);
  return s;
}

/* The same ssa:global_addr_hoist shape for _Complex float (LDRD pair) and
 * _Complex double (LDMIA quad). */
struct __attribute__((packed)) PF { char pad; _Complex float zf; } gpf = { 1, 3.0f + 4.0f * I };
__attribute__((noinline)) float sinkf(_Complex float z) { return __real__ z + __imag__ z; }
__attribute__((noinline)) void bumpf(void) { gpf.zf += 1.0f + 2.0f * I; }
__attribute__((noinline)) int ff(void) {
  int s = 0;
  s += (int)(sinkf(gpf.zf) * 10.0f); bumpf();
  s += (int)(sinkf(gpf.zf) * 10.0f); bumpf();
  s += (int)(sinkf(gpf.zf) * 10.0f); bumpf();
  s += (int)(sinkf(gpf.zf) * 10.0f); bumpf();
  s += (int)(sinkf(gpf.zf) * 10.0f); bumpf();
  s += (int)(sinkf(gpf.zf) * 10.0f);
  return s;
}

struct __attribute__((packed)) PD { char pad; _Complex double zd; } gpd = { 1, 3.0 + 4.0 * I };
__attribute__((noinline)) double sinkd(_Complex double z) { return __real__ z + __imag__ z; }
__attribute__((noinline)) void bumpd(void) { gpd.zd += 1.0 + 2.0 * I; }
__attribute__((noinline)) int fd(void) {
  int s = 0;
  s += (int)(sinkd(gpd.zd) * 10.0); bumpd();
  s += (int)(sinkd(gpd.zd) * 10.0); bumpd();
  s += (int)(sinkd(gpd.zd) * 10.0); bumpd();
  s += (int)(sinkd(gpd.zd) * 10.0); bumpd();
  s += (int)(sinkd(gpd.zd) * 10.0); bumpd();
  s += (int)(sinkd(gpd.zd) * 10.0);
  return s;
}

int main(void)
{
  printf("%d %d %d\n", fl(), fl2(), c0 + c1);
  printf("%d %d %d\n", f(5), f2(5), c0 + c1);
  printf("%d\n", f1());
  printf("%d\n", ff());
  printf("%d\n", fd());
  return 0;
}