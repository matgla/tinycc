/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Three gas directives the integrated assembler refused:
 *  - `.8byte` (the 8-byte sibling of `.2byte` / `.4byte`) had no token;
 *  - a nested `.rept` / `.irp`: the first `.endr` ended the outer block;
 *  - `.data 0` / `.text 0` / `.bss 0` (a subsection number) ate the line end
 *    with one next() too many. */
#include <stdio.h>

__asm__(".data\n"
        ".global q8\n"
        ".balign 8\n"
        "q8: .8byte 0x1122334455667788\n"
        ".global nest\n"
        "nest:\n"
        ".rept 2\n"
        ".rept 3\n"
        ".byte 1\n"
        ".endr\n"
        ".byte 2\n"
        ".endr\n"
        ".global irn\n"
        "irn:\n"
        ".irp v, 5, 6\n"
        ".rept 2\n"
        ".byte \\v\n"
        ".endr\n"
        ".endr\n"
        ".data 0\n"
        ".global tail\n"
        "tail: .byte 9\n"
        ".text 0\n");

extern unsigned char q8[8], nest[8], irn[4], tail[1];

int main(void)
{
  int i;
  for (i = 0; i < 8; i++)
    printf("%02x ", q8[i]);
  printf("\n");
  for (i = 0; i < 8; i++)
    printf("%d ", nest[i]);
  printf("\n%d %d %d %d | %d\n", irn[0], irn[1], irn[2], irn[3], tail[0]);
  return 0;
}
