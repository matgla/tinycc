#include <stdio.h>

/* docs/bugs/asm-macro-default-value-backslash-argument-rejected.md: a `.macro`
 * parameter's default value may be written with a backslash (`b=\a`).  The
 * parameter list was read without PARSE_FLAG_ACCEPT_STRAYS, so the definition
 * was refused with `error: stray '\' in program`.  GNU as reads the parameter
 * list as text and inserts the default's text where the body writes `\b`:
 * `\a` is inserted literally, so in a string it is the string parser's `\a`
 * (the letter 'a'), not the value of `a`.  base: stray '\' at the `.macro`
 * line, at every -O level. */

/* the report's reproducer: `da 4` takes the default of b, so dd is "xa". */
__asm__(".data\n"
        ".global dd\n"
        "dd:\n"
        ".macro da a, b=\\a\n"
        ".ascii \"x\\b\"\n"
        ".endm\n"
        "da 4\n"
        ".text\n");
extern unsigned char dd[];

/* the value of the preceding parameter does not change the default's text:
 * `da2 9` gives the same "xa" as `da 4`. */
__asm__(".pushsection .data\n"
        " .macro da2 a, b=\\a\n"
        " .ascii \"x\\b\"\n"
        " .endm\n"
        " .global dd2\n"
        "dd2:\n"
        " da2 9\n"
        " .popsection");
extern unsigned char dd2[];

/* an argument given at the call wins over the backslash default */
__asm__(".pushsection .data\n"
        " .macro da3 a, b=\\a\n"
        " .ascii \"x\\b\"\n"
        " .endm\n"
        " .global dd3\n"
        "dd3:\n"
        " da3 4, hello\n"
        " .popsection");
extern unsigned char dd3[];

/* a plain (no backslash) default still works */
__asm__(".pushsection .data\n"
        " .macro da4 a, b=hello\n"
        " .ascii \"x\\b\"\n"
        " .endm\n"
        " .global dd4\n"
        "dd4:\n"
        " da4 4\n"
        " .popsection");
extern unsigned char dd4[];

/* a backslash default is inserted literally, so `\b` in it is the string
 * escape for backspace, as GNU as assembles it */
__asm__(".pushsection .data\n"
        " .macro da5 a, b=\\b\n"
        " .ascii \"x\\b\"\n"
        " .endm\n"
        " .global dd5\n"
        "dd5:\n"
        " da5 4\n"
        " .popsection");
extern unsigned char dd5[];

/* a default naming another parameter's backslash form is not expanded
 * recursively either: c=\b inserts `\b` literally, a backspace */
__asm__(".pushsection .data\n"
        " .macro da6 a, b=\\a, c=\\b\n"
        " .ascii \"x\\b y\\c\"\n"
        " .endm\n"
        " .global dd6\n"
        "dd6:\n"
        " da6 4\n"
        " .popsection");
extern unsigned char dd6[];

/* a numeric default still works outside a string */
__asm__(".pushsection .data\n"
        " .macro num a, b=2\n"
        " .byte \\a, \\b\n"
        " .endm\n"
        " .global numtab\n"
        "numtab:\n"
        " num 1\n"
        " .popsection");
extern unsigned char numtab[];

int main(void)
{
    printf("%d %d\n", dd[0], dd[1]);
    printf("%d %d\n", dd2[0], dd2[1]);
    printf("%d %d %d %d %d %d\n", dd3[0], dd3[1], dd3[2], dd3[3], dd3[4], dd3[5]);
    printf("%d %d %d %d %d %d\n", dd4[0], dd4[1], dd4[2], dd4[3], dd4[4], dd4[5]);
    printf("%d %d\n", dd5[0], dd5[1]);
    printf("%d %d %d %d %d\n", dd6[0], dd6[1], dd6[2], dd6[3], dd6[4]);
    printf("%d %d\n", numtab[0], numtab[1]);
    return 0;
}
