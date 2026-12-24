#include <stdio.h>

/* Reproducer from docs/bugs/asm-macro-invocation-counter-at-rejected.md:
 * \@ in a .macro body expands to the macro invocation counter (0, 1, ...). */
__asm__(".data\n.macro num\n.long \\@\n.endm\n.globl mt\nmt:\nnum\nnum\n.text\n");
extern int mt[];

/* Neighbouring case the fix must keep: argument substitution still works
 * when the body also uses \@. */
__asm__(".data\n.macro addnum x\n.long \\x\n.long \\@\n.endm\n.globl an\nan:\naddnum 7\naddnum 9\n.text\n");
extern int an[];

int main(void)
{
    printf("%d %d\n", mt[0], mt[1]);
    printf("%d %d %d %d\n", an[0], an[1], an[2], an[3]);
    return 0;
}