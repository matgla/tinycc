/* On ARM GAS reads '@' as a line comment, so in
 * `.section foo,"aS",@progbits` the type never arrives as a token.  The
 * parser, after the flags string and the ',', advanced looking for the type,
 * found no '@'/'%' token (it was eaten by the comment) and then advanced once
 * more unconditionally — swallowing the first token of the *next* directive —
 * so the end-of-line check failed with "end of line expected".
 * See docs/bugs/asm-section-dot-type-after-comment-rejected.md.
 * Case 1 is the report's reproducer, unchanged.  Cases 2-4 are the
 * neighbouring forms the fix must keep working (no type at all, the type via
 * '%', and the same '@' shape through .pushsection, which shares the
 * parsing). */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's reproducer, unchanged */
__asm__(".section foo,\"aS\",@progbits\n"
        ".global val\n"
        "val: .byte 5\n"
        ".text\n");
extern unsigned char val[];

/* case 2: no type at all: `.section name,"flags"` is the valid form the
 * ARM comment leaves behind */
__asm__(".section bar,\"aS\"\n"
        ".global plain\n"
        "plain: .byte 6\n"
        ".text\n");
extern unsigned char plain[];

/* case 3: the type spelled with '%' arrives as a token and must still be
 * consumed (this form worked before the fix) */
__asm__(".section baz,\"aS\",%progbits\n"
        ".global typed\n"
        "typed: .byte 7\n"
        ".text\n");
extern unsigned char typed[];

/* case 4: the same '@' shape through .pushsection, then .popsection */
__asm__(".pushsection qux,\"aS\",@progbits\n"
        ".global pushed\n"
        "pushed: .byte 8\n"
        ".popsection\n");
extern unsigned char pushed[];

#else
unsigned char val[] = { 5 };
unsigned char plain[] = { 6 };
unsigned char typed[] = { 7 };
unsigned char pushed[] = { 8 };
#endif

int main(void)
{
    printf("%d %d %d %d\n", val[0], plain[0], typed[0], pushed[0]);
    return 0;
}