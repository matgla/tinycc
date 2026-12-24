#include <stdio.h>

/* docs/bugs/asm-macro-default-arguments-rejected.md: a `.macro` parameter may
 * carry a default value (`b=2`) or a GAS attribute (`b:req`), and a call may
 * omit an argument: it then takes its default, or an empty argument when it has
 * none.  The report's reproducer, unchanged, plus the neighbouring shapes the
 * fix must keep: an explicit argument overriding a default, an omitted argument
 * with no default, an empty middle argument, and a `:req` parameter that is
 * given.  `.syntax unified`/`.thumb` are ARM spellings and are the only part of
 * the reproducer that is guarded. */

/* the report's reproducer: `emit 1` takes the default of b, so tab is 01 02.
 * base: `error: argument name expected` at the `=` of `b=2`. */
__asm__(
#ifdef __arm__
        ".syntax unified\n"
        ".thumb\n"
#endif
        ".macro emit a, b=2\n"
        ".byte \\a, \\b\n"
        ".endm\n"
        ".data\n"
        ".global tab\n"
        "tab:\n"
        "emit 1\n"
        ".text\n");
extern unsigned char tab[];

/* an argument given at the call wins over the default */
__asm__(".pushsection .data\n"
        " .macro emit2 a, b=2\n"
        " .byte \\a, \\b\n"
        " .endm\n"
        " .global tab2\n"
        "tab2:\n"
        " emit2 1, 7\n"
        " .popsection");
extern unsigned char tab2[];

/* an omitted argument with no default is an empty one: `.byte 5\b` becomes
 * `.byte 5`, and an unsubstituted `\b` would not assemble.
 * base: `error: not enough arguments for macro 'tail3'`. */
__asm__(".pushsection .data\n"
        " .macro tail3 a, b\n"
        " .byte \\a\n"
        " .byte 5\\b\n"
        " .endm\n"
        " .global tab3\n"
        "tab3:\n"
        " tail3 3\n"
        " .popsection");
extern unsigned char tab3[];

/* an empty middle argument is empty too: the shape GNU as and tcc agree on.
 * base: assembles. */
__asm__(".pushsection .data\n"
        " .macro mid4 a, b, c\n"
        " .byte \\a\n"
        " .byte 6\\b\n"
        " .byte \\c\n"
        " .endm\n"
        " .global tab4\n"
        "tab4:\n"
        " mid4 2,,4\n"
        " .popsection");
extern unsigned char tab4[];

/* a `:req` attribute parses, and a required argument that is given is used.
 * base: `error: argument name expected` at the `:` of `b:req`. */
__asm__(".pushsection .data\n"
        " .macro reqm a, b:req\n"
        " .byte \\a, \\b\n"
        " .endm\n"
        " .global tab5\n"
        "tab5:\n"
        " reqm 1, 9\n"
        " .popsection");
extern unsigned char tab5[];

int main(void)
{
    printf("%d %d\n", tab[0], tab[1]);
    printf("%d %d\n", tab2[0], tab2[1]);
    printf("%d %d\n", tab3[0], tab3[1]);
    printf("%d %d %d\n", tab4[0], tab4[1], tab4[2]);
    printf("%d %d\n", tab5[0], tab5[1]);
    return 0;
}
