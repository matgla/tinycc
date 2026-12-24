#include <stdio.h>

/* docs/bugs/asm-org-fill-argument-rejected.md: `.org` takes an optional fill
 * byte (`.org N, fill`), but `asm_parse_directive` parsed only the position and
 * jumped to zero_pad without looking for `,`, refusing the valid form.  The
 * report's reproducer, unchanged (its `.syntax unified`/`.thumb` are ARM
 * spellings and are the only part guarded), plus the neighbouring shapes the
 * fix must keep: `.org` with no fill (zero padding) and an expression fill. */

/* the report's reproducer: tab is placed at 4 and filled with 0xff, so
 * tab[3] is 255.  base: `error: end of line expected` at the `,` after `4`. */
__asm__(
#ifdef __arm__
        ".syntax unified\n"
        ".thumb\n"
#endif
        ".data\n"
        ".global tab\n"
        "tab:\n"
        ".org 4, 0xff\n"
        ".text\n");
extern unsigned char tab[];

/* no fill: `.org 8` zero-pads to 8, the shape that already worked */
__asm__(".pushsection .data\n"
        " .global tab2\n"
        "tab2:\n"
        " .org 8\n"
        " .popsection");
extern unsigned char tab2[];

/* the fill may be an expression */
__asm__(".pushsection .data\n"
        " .global tab3\n"
        "tab3:\n"
        " .org 12, 0x10 + 2\n"
        " .popsection");
extern unsigned char tab3[];

int main(void)
{
    printf("%d\n", tab[3]);
    printf("%d %d\n", tab2[0], tab2[3]);
    printf("%d\n", tab3[3]);
    return 0;
}