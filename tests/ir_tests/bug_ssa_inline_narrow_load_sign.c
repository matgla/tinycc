/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

/* ssa_gen_arm_fuse_store_src_through_add_imm moved a load onto the address ADD
   with the width of the dereference but not its signedness: an unsigned field
   passed to an inlined function arrived sign-extended. */
#include <stdio.h>

struct fields {
  int pad;
  char c;
  unsigned char uc;
  signed char sc;
  unsigned short us;
  short ss;
  unsigned short a[4];
  unsigned char b[4];
};

static struct fields conf = {
    0, 255, 254, -2, 65535, -3, {65534, 65533, 65532, 65531}, {253, 252, 251, 250}};

__attribute__((noinline)) struct fields *get(void) { return &conf; }

static int from_char(char v) { return v; }
static int from_uchar(unsigned char v) { return v; }
static int from_schar(signed char v) { return v; }
static int from_ushort(unsigned short v) { return v; }
static int from_short(short v) { return v; }

__attribute__((noinline)) int mla_char(int x, int y) {
  return x * y + from_char(get()->c);
}
__attribute__((noinline)) int mla_uchar(int x, int y) {
  return x * y + from_uchar(get()->uc);
}
__attribute__((noinline)) int mla_ushort(int x, int y) {
  return x * y + from_ushort(get()->us);
}
__attribute__((noinline)) int element(int i) { return from_ushort(get()->a[i]); }
__attribute__((noinline)) int byte_element(int i) {
  return from_uchar(get()->b[i]);
}

int main(void) {
  volatile int two = 2;
  int c = from_char(get()->c);
  int uc = from_uchar(get()->uc);
  int sc = from_schar(get()->sc);
  int us = from_ushort(get()->us);
  int ss = from_short(get()->ss);

  /* plain char is unsigned on ARM */
  printf("fields %d %d %d %d %d\n", c, uc, sc, us, ss);
  if (from_char(get()->c) != 255)
    printf("compare wrong\n");
  if (from_ushort(get()->us) != 65535)
    printf("compare wrong\n");
  printf("elements %d %d %d %d\n", element(0), element(two), byte_element(0),
         byte_element(two));
  printf("accumulated %d %d %d\n", mla_char(two, 1000), mla_uchar(two, 1000),
         mla_ushort(two, 1000));
  return 0;
}
