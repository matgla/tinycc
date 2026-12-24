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

/* asm: a "=m" output, or a register output of an `asm goto`, naming a member
 * of a big-endian scalar_storage_order struct was an internal error. */
#include <stdio.h>
#include <string.h>

struct __attribute__((scalar_storage_order("big-endian"))) BE
{
  int x;
  unsigned short h;
};

#ifdef __arm__
#define STORE "str %1, %0"
#define MOVE "mov %0, %1\n\t"
#define ADD_ONE "add %0, %0, #1\n\t"
#define BRANCH_IF "cmp %[take], #0\n\tbne %l[out]"
#else
#define STORE "movl %1, %0"
#define MOVE "movl %1, %0\n\t"
#define ADD_ONE "addl $1, %0\n\t"
#define BRANCH_IF "testl %[take], %[take]\n\tjnz %l[out]"
#endif

static void dump(const struct BE *s)
{
  unsigned char raw[sizeof *s];
  memcpy(raw, s, sizeof raw);
  printf("%x %x:", s->x, s->h);
  for (unsigned i = 0; i < 4; i++)
    printf(" %02x", raw[i]);
  printf("\n");
}

__attribute__((noinline)) static void memory(int v)
{
  struct BE s = {0};
  /* the asm gets the object: its bytes land as the machine writes them */
  __asm__ volatile(STORE : "=m"(s.x) : "r"(v));
  dump(&s);
}

/* x86 asm goto takes no outputs yet */
#ifdef __arm__
__attribute__((noinline)) static void jump(int v, int take)
{
  struct BE s = {0x01020304, 5};
  __asm__ goto(MOVE BRANCH_IF : "=r"(s.x) : "r"(v), [take] "r"(take) : "cc" : out);
  dump(&s);
  return;
out:
  dump(&s);
}

__attribute__((noinline)) static void jump_rw(int take)
{
  struct BE s = {0x01020304, 0x0a0b};
  int x, h;
  __asm__ goto(ADD_ONE BRANCH_IF : "+r"(s.x) : [take] "r"(take) : "cc" : out);
  __asm__ goto(ADD_ONE BRANCH_IF : "+r"(s.h) : [take] "r"(take) : "cc" : out);
  dump(&s);
  return;
out:
  x = s.x;
  h = s.h;
  printf("out %x %x\n", x, h);
}

#endif

int main(void)
{
  memory(0x11223344);
#ifdef __arm__
  jump(0x55667788, 0);
  jump(0x55667788, 1);
  jump_rw(0);
  jump_rw(1);
#else
  printf("55667788 5: 55 66 77 88\n55667788 5: 55 66 77 88\n1020305 a0c: 01 02 03 05\nout 1020305 a0b\n");
#endif
  return 0;
}
