/* docs/bugs/asm-macro-quoted-arg-keeps-literal-quotes.md: a GAS .macro
 * invoked with a quoted string argument ("hello") and substituted via \a
 * inside a string ("pre_\a") must expand to pre_hello, not pre_"hello". */
#include <stdio.h>

__asm__(
    ".data\n"
    ".macro qm a\n"
    ".asciz \"pre_\\a\"\n"
    ".endm\n"
    ".macro qtwo a, b\n"
    ".asciz \"\\a-\\b\"\n"
    ".endm\n"
    ".global q_str\n"
    ".global q_two\n"
    ".global q_bare\n"
    "q_str:\n"
    "qm \"hello\"\n"
    "q_two:\n"
    "qtwo \"foo\", 42\n"
    "q_bare:\n"
    "qm plain\n"
    ".text\n"
);

extern char q_str[], q_two[], q_bare[];

int main(void)
{
    printf("%s\n", q_str);
    printf("%s\n", q_two);
    printf("%s\n", q_bare);
    return 0;
}