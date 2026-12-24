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

/* asm: every directive operand was narrowed to int. A .sleb128 takes all 64
 * bits, a fill value its low bytes; a size or count that does not fit is an
 * error (diagnostics/asm_operand_out_of_range). */
#include <stdio.h>

__asm__(".data\n.globl wide\nwide:\n"
        ".sleb128 0x100000000\n"
        ".fill 2, 1, 0x1234567890\n"
        ".space 3, -1\n"
        ".globl wide_end\nwide_end:\n.text\n");

extern unsigned char wide[], wide_end[];

int main(void)
{
  for (unsigned char *p = wide; p != wide_end; p++)
    printf("%02x ", *p);
  printf("\n");
  return 0;
}
