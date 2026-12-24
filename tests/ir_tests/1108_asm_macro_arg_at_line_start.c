#include <stdio.h>

/* docs/bugs/asm-macro-arg-at-line-start-not-substituted.md: a `\arg` that
 * is the first token of a .macro body line is not substituted (a
 * TOK_LINENUM between `\` and the name is dropped by the expansion), so
 * the label is defined as the bare argument name `a`, not as `foo`.
 * Registered as xfail for that report. */
#ifdef __arm__
__asm__(".data\n"
        ".macro mk a\n"
        "\\a:\n"
        ".byte 6\n"
        ".endm\n"
        ".global foo\n"
        "mk foo\n"
        ".text\n");
extern unsigned char foo[];
#else
unsigned char foo[] = { 6 };
#endif

int main(void)
{
    printf("%d\n", foo[0]);
    return 0;
}
