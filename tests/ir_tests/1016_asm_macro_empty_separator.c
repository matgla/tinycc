#include <stdio.h>

/* docs/bugs/asm-macro-empty-separator-rejected.md: GAS's \() (the empty
   separator) in a .macro body must expand to nothing, where the argument
   stands alone: .long \v\() is .long <value>. */
__asm__(".data\n"
        ".macro one v\n"
        ".long \\v\\()\n"
        ".endm\n"
        ".macro two v w\n"
        ".long \\v\\(), \\w\\()\n"
        ".endm\n"
        ".globl mt\n"
        "mt:\n"
        "one 4\n"
        "one 5\n"
        "two 6, 7\n"
        ".text\n");

extern int mt[];

int main(void)
{
    printf("%d %d\n", mt[0], mt[1]);
    return 0;
}