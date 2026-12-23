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

/* inline asm: the prolog parks a permuted input on the stack and pops it into
 * its destination. The pair was written past ot(), so the register-content
 * caches did not see the pop. Two permutation cycles, and callee-saved
 * clobbers restored after the outputs are stored. */
#include <stdio.h>

__attribute__((noinline)) int two_cycles(int a, int b, int c, int d)
{
  register int x __asm__("r0") = b;
  register int y __asm__("r1") = a;
  register int z __asm__("r2") = d;
  register int w __asm__("r3") = c;
  int o;
  __asm__ volatile("add %0, %1, %2, lsl #4\n"
                   "add %0, %0, %3, lsl #8\n"
                   "add %0, %0, %4, lsl #12\n"
                   : "=&r"(o)
                   : "r"(x), "r"(y), "r"(z), "r"(w));
  return o;
}

__attribute__((noinline)) int saved(int a, int b, int c, int d)
{
  int o;
  __asm__ volatile("sub %0, %1, %2\n"
                   "add %0, %0, %3\n"
                   "sub %0, %0, %4\n"
                   : "=r"(o)
                   : "r"(d), "r"(c), "r"(b), "r"(a)
                   : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11");
  return o * 100 + a + d;
}

int main(void)
{
  printf("%x\n", two_cycles(1, 2, 3, 4));
  printf("%d\n", saved(1, 2, 30, 40));
  return 0;
}
