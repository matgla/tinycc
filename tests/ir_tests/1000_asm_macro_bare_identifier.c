#include <stdio.h>

/* docs/bugs/asm-macro-substitutes-bare-identifier.md:
 * GAS substitutes a macro argument only where the body writes \arg; a bare
 * identifier with the argument's name is an ordinary symbol.  The report's
 * reproducer (unchanged) plus a multi-argument case where bare identifiers
 * a and b share names with the macro arguments. */
__asm__(".pushsection .data\n"
        " .balign 4\n"
        " .globl tab\n"
        "tab:\n"
        " .byte 1\n"
        " .set x, 9\n"
        " .macro m x\n"
        " .byte x\n"
        " .byte \\x\n"
        " .endm\n"
        " m 5\n"
        " .popsection");

__asm__(".pushsection .data\n"
        " .balign 4\n"
        " .globl tab2\n"
        "tab2:\n"
        " .set a, 3\n"
        " .set b, 4\n"
        " .macro m2 a, b\n"
        " .byte a\n"
        " .byte \\a\n"
        " .byte \\b\n"
        " .endm\n"
        " m2 7, 8\n"
        " .popsection");

extern unsigned char tab[];
extern unsigned char tab2[];

int main(void)
{
    for (int i = 0; i < 3; i++)
        printf("%d\n", tab[i]);
    for (int i = 0; i < 3; i++)
        printf("%d\n", tab2[i]);
    return 0;
}