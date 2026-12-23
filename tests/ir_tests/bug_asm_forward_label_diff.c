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

/* asm: a data directive naming a label difference whose labels are defined
 * later was "invalid operation with label". The difference is now patched in
 * once the labels are known. */
#include <stdio.h>

int ext_v = 3;

__asm__(".data\n.balign 4\n"
        ".globl local_diff\nlocal_diff: .long 2f - 1f\n"
        "1: .long 7\n.long 8\n2: .long 9\n"
        ".globl named_diff\nnamed_diff: .long e1 - s1\n"
        "s1: .long 1\n.long 2\ne1:\n.long 5\n"
        ".globl nested_diff\nnested_diff: .long 9 - (b1 - a1)\n"
        "a1: .long 0\nb1:\n"
        ".globl offset_diff\noffset_diff: .long (y1 - x1) + 100, y1 - x1 - 1\n"
        "x1: .long 0, 0\ny1:\n"
        ".globl narrow_diff\nnarrow_diff: .short q1 - p1\n.byte q1 - p1, 0\n"
        "p1: .long 0, 0, 0\nq1:\n"
        ".globl half_known\np2: .long 0\nhalf_known: .short q2 - p2, 0\nq2:\n"
        ".globl back_diff\nb3: .long 0, 0\nback_diff: .long back_diff - b3, b3 - .\n"
        ".globl far_diff\nfar_diff: .long te1 - ts1\n"
        ".globl pc_diff\npc_diff: .long ext_v - 1f\n"
        "1: .long 0\n"
        ".section .rodata\nts1: .long 1, 2, 3\nte1:\n"
        ".text\n");

extern int local_diff, named_diff, nested_diff, offset_diff[2], back_diff[2], far_diff, pc_diff;
extern short narrow_diff[2], half_known[2];
extern int in_func_diff;

static int text_diff(void)
{
  int r;
  __asm__ volatile(".pushsection .data\n.balign 4\n.globl in_func_diff\n"
                   "in_func_diff: .long 4f - 3f\n3: .short 1\n4:\n.popsection\n");
  __asm__ volatile("b 2f\n.balign 4\n1: .long 4f - 3f\n2: ldr %0, 1b\nb 5f\n3: nop\nnop\n4:\n5:\n" : "=r"(r));
  return r;
}

int main(void)
{
  int in_text = text_diff();
  printf("%d %d %d\n", local_diff, named_diff, nested_diff);
  printf("%d %d\n", offset_diff[0], offset_diff[1]);
  printf("%d %d %d\n", narrow_diff[0], narrow_diff[1], half_known[0]);
  printf("%d %d %d\n", back_diff[0], back_diff[1], far_diff);
  printf("%d\n", *(int *)((char *)(&pc_diff + 1) + pc_diff));
  printf("%d %d\n", in_func_diff, in_text);
  return 0;
}
