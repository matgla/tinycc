/* The arguments after the section type in .section / .pushsection (entsize,
 * COMDAT group name, linkage) were not consumed, so a valid directive like
 * `.section .rodata.str1.1,"aMS",%progbits,1` — what GCC emits for mergeable
 * strings — was refused with "end of line expected".
 * See docs/bugs/asm-section-entsize-group-args-rejected.md.
 * Case 1 is the report's reproducer, unchanged. Cases 2-4 are the neighbouring
 * forms the fix must keep working (and the same extra arguments through
 * .pushsection, which shares the parsing). */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's reproducer, unchanged: entsize argument after %progbits */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".section .rodata.str1.1,\"aMS\",%progbits,1\n"
        ".global tab\n"
        "tab: .asciz \"x\"\n"
        ".text\n");
extern unsigned char tab[];

/* case 2: the three-argument form with %type and no extra arguments.  (`@type`
 * is not a case here: on ARM GAS '@' starts a line comment, so `@progbits`
 * would be a comment, not a type — that shape is refused, see
 * docs/bugs/asm-section-dot-type-after-comment-rejected.md) */
__asm__(".section .rodata.sec2,\"aS\",%progbits\n"
        ".global plain\n"
        "plain: .byte 7\n"
        ".text\n");
extern unsigned char plain[];

/* case 3: COMDAT group form: group name and linkage after the type */
__asm__(".section .text.grp,\"axG\",%progbits,grp,comdat\n"
        ".global com\n"
        "com: .byte 9\n"
        ".text\n");
extern unsigned char com[];

/* case 4: .pushsection with the same extra arguments, then .popsection */
__asm__(".pushsection .rodata.str1.4,\"aMS\",%progbits,1\n"
        ".global pushtab\n"
        "pushtab: .asciz \"y\"\n"
        ".popsection\n");
extern unsigned char pushtab[];

#else
unsigned char tab[] = { 'x', 0 };
unsigned char plain[] = { 7 };
unsigned char com[] = { 9 };
unsigned char pushtab[] = { 'y', 0 };
#endif

int main(void)
{
    printf("%d %d %d %d\n", tab[0], plain[0], com[0], pushtab[0]);
    return 0;
}