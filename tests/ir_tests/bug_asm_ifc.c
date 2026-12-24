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

/* asm: `.ifc` and `.ifnc` were "unsupported assembler directive" unless the
 * block around them was skipped. */
#include <stdio.h>

__asm__(".data\n.balign 4\n.globl tab\ntab:\n"
        /* the report's: the quotes are part of the text */
        ".ifc \"foo\",foo\n.long 1\n.else\n.long 2\n.endif\n"
        ".ifnc \"foo\",foo\n.long 3\n.else\n.long 4\n.endif\n"
        /* blanks around the tokens do not count */
        ".ifc  a + b ,a+b\n.long 5\n.else\n.long 6\n.endif\n"
        ".ifc A,a\n.long 7\n.elseif 1\n.long 8\n.endif\n"
        /* inside a string they do */
        ".ifc \"a b\",\"a  b\"\n.long 9\n.else\n.long 10\n.endif\n"
        /* the usual use: a macro argument, maybe empty */
        ".macro pick reg\n"
        ".ifc \\reg,\n.long 100\n.else\n"
        ".ifc \\reg,r0\n.long 101\n.else\n.long 102\n.endif\n"
        ".endif\n.endm\n"
        "pick\npick r0\npick r1\n"
        ".ifnc r0,r0\n.long 11\n.endif\n"
        ".long -1\n.text\n");

extern int tab[];

int main(void)
{
  for (int i = 0; tab[i] != -1; i++)
    printf("%d ", tab[i]);
  printf("\n");
  return 0;
}
