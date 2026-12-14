#include <stdio.h>

/* docs/bugs/asm-nested-macro-endm-not-found.md: a `.macro` defined inside a
 * `.macro` body ends the outer macro at the inner `.endm`, because the body
 * collection counts no nested `.macro`. GNU as nests: each `.endm` closes the
 * innermost open `.macro`. The report's reproducer, unchanged, plus the
 * neighbouring shapes the fix must keep: an inner macro defined in the body
 * and invoked from inside that same body, and a three-level nesting. */

/* the report's reproducer: GNU as gives .data = 05 06.
 * base: `error: stray '\' in program`, every level. */
__asm__(".macro outer a\n"
        ".macro inner b\n"
        ".byte \\b\n"
        ".endm\n"
        ".byte \\a\n"
        ".endm\n"
        ".data\n"
        ".global nm\n"
        "nm: outer 5\n"
        "inner 6\n"
        ".text\n");
extern unsigned char nm[];

/* an inner macro defined in the body and invoked from inside that same body:
 * the expansion defines it first, then the invocation emits \b (4 9).
 * base: `error: stray '\' in program`. */
__asm__(".macro outer2 a\n"
        ".macro inner2 b\n"
        ".byte \\b\n"
        ".endm\n"
        ".byte \\a\n"
        "inner2 9\n"
        ".endm\n"
        ".data\n"
        ".global nm2\n"
        "nm2: outer2 4\n"
        ".text\n");
extern unsigned char nm2[];

/* three levels of `.macro` inside a body: each `.endm` closes the innermost
 * open `.macro`, so nm3 is 1 2 3.
 * base: `error: stray '\' in program`. */
__asm__(".macro lvl1 p\n"
        ".macro lvl2 q\n"
        ".macro lvl3 r\n"
        ".byte \\r\n"
        ".endm\n"
        ".byte \\q\n"
        ".endm\n"
        ".byte \\p\n"
        ".endm\n"
        ".data\n"
        ".global nm3\n"
        "nm3: lvl1 1\n"
        "lvl2 2\n"
        "lvl3 3\n"
        ".text\n");
extern unsigned char nm3[];

int main(void)
{
    printf("%d %d\n", nm[0], nm[1]);
    printf("%d %d\n", nm2[0], nm2[1]);
    printf("%d %d %d\n", nm3[0], nm3[1], nm3[2]);
    return 0;
}