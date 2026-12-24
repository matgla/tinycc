#include <stdio.h>

/* docs/bugs/asm-macro-argument-not-concatenated-with-adjacent-text.md: GAS
 * substitutes a .macro argument as text, so an argument next to other text
 * joins with it: `.byte 5\b` with b=2 is `.byte 52`.  tcc substituted the
 * argument's tokens, leaving `5` and `2` as two adjacent numbers. */

/* the report's reproducer: tt is 52 01. */
#ifdef __arm__
__asm__(".data\n"
        ".global tt\n"
        "tt:\n"
        ".macro tx a, b\n"
        ".byte 5\\b\n"
        ".byte \\a\n"
        ".endm\n"
        "tx 1, 2\n"
        ".text\n");
extern unsigned char tt[];
#else
unsigned char tt[] = { 52, 1 };
#endif

/* neighbours the fix must keep, and adjacent forms it must join:
 * prefix:    1\a with a=2 is 12
 * suffix:    \a\b with a=3, b=0 is 30 (a digit after \a would be part of
 *            the argument's name, as in GAS, so a second argument joins it)
 * arg-arg:   \a\b with a=1, b=2 is 12
 * multi:     5\a with a=2+3 is 52+3 = 55
 * empty:     5\a and \a+5 with a omitted are 5 and 5
 * ident:     .byte \a\b (foo, _val) and .byte pre_\name (bar) read the
 *            constants foo_val and pre_bar set plainly above
 * separator: \a, \b / \a+1 / \a: / \a alone keep their separators */
#ifdef __arm__
__asm__(".data\n"
        ".global pre\n"
        "pre:\n"
        ".macro pref a\n"
        ".byte 1\\a\n"
        ".endm\n"
        "pref 2\n"
        ".global suf\n"
        "suf:\n"
        ".macro suff a, b\n"
        ".byte \\a\\b\n"
        ".endm\n"
        "suff 3, 0\n"
        ".global both\n"
        "both:\n"
        ".macro bothm a, b\n"
        ".byte \\a\\b\n"
        ".endm\n"
        "bothm 1, 2\n"
        ".global multi\n"
        "multi:\n"
        ".macro mult a\n"
        ".byte 5\\a\n"
        ".endm\n"
        "mult 2+3\n"
        ".global gap\n"
        "gap:\n"
        ".macro gapm a\n"
        ".byte 5\\a\n"
        ".byte \\a+5\n"
        ".endm\n"
        "gapm\n"
        ".global ident\n"
        "ident:\n"
        ".set foo_val, 7\n"
        ".set pre_bar, 9\n"
        ".set foo, 6\n"
        ".macro mk a, b\n"
        ".byte \\a\\b\n"
        ".endm\n"
        "mk foo, _val\n"
        ".macro mkp name\n"
        ".byte pre_\\name\n"
        ".endm\n"
        "mkp bar\n"
        ".macro lab a\n"
        ".byte \\a\n"
        ".endm\n"
        "lab foo\n"
        ".global sep\n"
        "sep:\n"
        ".macro sepm a, b\n"
        ".byte \\a, \\b\n"
        ".byte \\a+1\n"
        ".byte \\a\n"
        ".endm\n"
        "sepm 4, 8\n"
        ".text\n");
extern unsigned char pre[];
extern unsigned char suf[];
extern unsigned char both[];
extern unsigned char multi[];
extern unsigned char gap[];
extern unsigned char ident[];
extern unsigned char sep[];
#else
unsigned char pre[] = { 12 };
unsigned char suf[] = { 30 };
unsigned char both[] = { 12 };
unsigned char multi[] = { 55 };
unsigned char gap[] = { 5, 5 };
unsigned char ident[] = { 7, 9, 6 };
unsigned char sep[] = { 4, 8, 5, 4 };
#endif

int main(void)
{
    printf("%d %d\n", tt[0], tt[1]);
    printf("%d\n", pre[0]);
    printf("%d\n", suf[0]);
    printf("%d\n", both[0]);
    printf("%d\n", multi[0]);
    printf("%d %d\n", gap[0], gap[1]);
    printf("%d %d %d %d\n", ident[0], ident[1], sep[0], sep[1]);
    printf("%d %d %d\n", sep[2], sep[3], ident[2]);
    return 0;
}
