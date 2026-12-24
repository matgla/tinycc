/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `$' begins and continues a symbol name for GNU as; `.global $g' was refused
   ("identifier expected").  As an operand's prefix it stays one. */
#include <stdio.h>
__asm__(".data\n"
        ".balign 4\n"
        ".global $g, .$g, .$g.c\n"
        ".type $g, %object\n"
        "$g: .long 11, a$b - $g\n"
        ".$g: .long 12\n"
        ".$g.c: .long 13\n"
        "a$b: .long 14\n"
        ".set $five, 5\n"
        ".long $five + 1\n"
        ".macro word_of name\n"
        ".long \\name - $g\n"
        ".endm\n"
        "word_of a$b\n"
        ".text\n");
extern int plain[] __asm__("$g");
extern int dotted __asm__(".$g");
extern int dotted2 __asm__(".$g.c");
int main(void)
{
  int r;
#ifdef __x86_64__
  __asm__("movl $7, %0" : "=r"(r));
#else
  __asm__("movw %0, $7" : "=r"(r));
#endif
  printf("%d %d %d %d %d %d %d %d\n", plain[0], plain[1], dotted, dotted2, plain[4], plain[5], plain[6], r);
  return 0;
}
