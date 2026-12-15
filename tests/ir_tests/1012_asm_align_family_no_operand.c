// expect: 1 2
// 0 1 2 3 4
// GNU as accepts .balign/.p2align/.skip/.space with the operand omitted
// and treats each as a no-op (align 1, no bytes skipped).  tcc refused
// them with "bad expression syntax" (docs/bugs/asm-align-family-no-operand-rejected.md).
#include <stdio.h>

// The report's reproducer, unchanged.
__asm__(".data\n"
        ".global tab\n"
        "tab:\n"
        ".byte 1\n"
        ".balign\n"
        ".byte 2\n"
        ".text\n");
extern unsigned char tab[];

// The report's measured case: la..le at 0, 1, 2, 3, 4.
__asm__(".data\n"
        ".global la\n"
        "la:\n"
        ".byte 1\n"
        ".balign\n"
        "lb:\n"
        ".byte 2\n"
        ".p2align\n"
        "lc:\n"
        ".byte 3\n"
        ".skip\n"
        "ld:\n"
        ".byte 4\n"
        ".space\n"
        "le:\n"
        ".byte 5\n"
        ".text\n");
extern unsigned char la, lb, lc, ld, le;

int main(void)
{
    printf("%d %d\n", tab[0], tab[1]);
    printf("%d %d %d %d %d\n", la, lb, lc, ld, le);
    return 0;
}