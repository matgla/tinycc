#include <stdio.h>

/* docs/bugs/asm-macro-vararg-attribute-unsupported.md: `.macro va a:vararg`
 * collects every argument from the vararg parameter onward into that one
 * parameter, commas included, so `.byte \a` with `va 1, 2, 3` emits
 * `01 02 03`.  The report's reproducer, plus neighbouring shapes the fix
 * must keep: a fixed parameter before the vararg one, a single value for
 * the vararg parameter, expressions in the collected arguments, and a
 * plain (non-vararg) macro that still splits its arguments at commas. */

__asm__(".data\n"
        ".macro va a:vararg\n"
        ".byte \\a\n"
        ".endm\n"
        ".global va_tab\n"
        "va_tab:\n"
        "va 1, 2, 3\n"
        ".text\n");
extern unsigned char va_tab[];

/* a fixed parameter is taken first; the rest, commas included, is the
 * vararg parameter's argument. */
__asm__(".pushsection .data\n"
        " .macro vb a, b:vararg\n"
        " .byte \\a, \\b\n"
        " .endm\n"
        " .global vb_tab\n"
        "vb_tab:\n"
        " vb 10, 20, 30, 40\n"
        " .popsection");
extern unsigned char vb_tab[];

/* a single value for the vararg parameter is just that value. */
__asm__(".pushsection .data\n"
        " .macro vc a:vararg\n"
        " .byte \\a\n"
        " .endm\n"
        " .global vc_tab\n"
        "vc_tab:\n"
        " vc 42\n"
        " .popsection");
extern unsigned char vc_tab[];

/* the collected argument keeps its expression tokens, not just numbers. */
__asm__(".pushsection .data\n"
        " .macro ve a:vararg\n"
        " .byte \\a\n"
        " .endm\n"
        " .global ve_tab\n"
        "ve_tab:\n"
        " ve 1+2, 3*4\n"
        " .popsection");
extern unsigned char ve_tab[];

/* a plain macro still splits at every comma. */
__asm__(".pushsection .data\n"
        " .macro vp a, b\n"
        " .byte \\a, \\b\n"
        " .endm\n"
        " .global vp_tab\n"
        "vp_tab:\n"
        " vp 4, 5\n"
        " .popsection");
extern unsigned char vp_tab[];

int main(void)
{
    printf("%d %d %d\n", va_tab[0], va_tab[1], va_tab[2]);
    printf("%d %d %d %d\n", vb_tab[0], vb_tab[1], vb_tab[2], vb_tab[3]);
    printf("%d\n", vc_tab[0]);
    printf("%d %d\n", ve_tab[0], ve_tab[1]);
    printf("%d %d\n", vp_tab[0], vp_tab[1]);
    return 0;
}
