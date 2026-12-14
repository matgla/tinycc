#include <stdio.h>

/* docs/bugs/asm-macro-arg-not-substituted-in-string.md: GAS substitutes \arg
 * inside a quoted string of a .macro body, before that string's escapes are
 * processed.  tcc substituted only a body token equal to the argument's name,
 * and a string is one token copied unchanged, so the text kept "\val" and the
 * escape processing turned \v into a vertical tab. */

/* the report's reproducer, unchanged: prints abc; the unfixed compiler prints
 * a vertical tab and "al" at every -O level. */
#ifdef __arm__
__asm__(".data\n"
        ".global tab\n"
        ".macro name val\n"
        ".asciz \"\\val\"\n"
        ".endm\n"
        "tab:\n"
        "name abc\n"
        ".text\n");
extern char tab[];
#else
char tab[] = "abc";
#endif

/* neighbours the fix must keep, in the same shape:
 * quoted: \arg in a string next to the string's own escape -> hi <TAB>;
 * bare:   the argument's name written without '\' in a string stays text;
 * plain:  a string with no \arg reference keeps its escapes;
 * num/dec: \arg outside a string is still substituted, and a numeric
 *          argument substitutes into a string as its digits. */
#ifdef __arm__
__asm__(".data\n"
        ".global tab1\n"
        "tab1:\n"
        ".macro quoted s\n"
        ".asciz \"\\s\\t\"\n"
        ".endm\n"
        "quoted hi\n"
        ".global tab2\n"
        "tab2:\n"
        ".macro bare val\n"
        ".asciz \"val\"\n"
        ".endm\n"
        "bare abc\n"
        ".global tab3\n"
        "tab3:\n"
        ".macro plain s\n"
        ".asciz \"a\\nb\\t\"\n"
        ".endm\n"
        "plain hi\n"
        ".global tab4\n"
        "tab4:\n"
        ".macro num v\n"
        ".byte \\v\n"
        ".endm\n"
        "num 66\n"
        ".global tab5\n"
        "tab5:\n"
        ".macro dec v\n"
        ".asciz \"\\v!\"\n"
        ".endm\n"
        "dec 42\n"
        ".text\n");
extern char tab1[];
extern char tab2[];
extern char tab3[];
extern unsigned char tab4[];
extern char tab5[];
#else
char tab1[] = "hi\t";
char tab2[] = "val";
char tab3[] = "a\nb\t";
unsigned char tab4[] = { 66 };
char tab5[] = "42!";
#endif

static void prbytes(const char *p, int n)
{
    int i;
    for (i = 0; i < n; i++)
        printf("%d ", (unsigned char)p[i]);
    printf("\n");
}

int main(void)
{
    printf("%s\n", tab); /* abc */
    prbytes(tab1, 4);    /* 104 105 9 0 */
    prbytes(tab2, 4);    /* 118 97 108 0 */
    prbytes(tab3, 5);    /* 97 10 98 9 0 */
    printf("%d\n", tab4[0]); /* 66 */
    prbytes(tab5, 4);    /* 52 50 33 0 */
    return 0;
}
