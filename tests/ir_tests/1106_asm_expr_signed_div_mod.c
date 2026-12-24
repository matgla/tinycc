/* docs/bugs/asm-expr-signed-div-mod-evaluated-unsigned.md:
 * asm_expr_prod applied `/` and `%` to ExprValue.v directly.  v is
 * uint64_t, so a negative operand was divided as a huge unsigned
 * number; GAS evaluates `/` and `%` signed (truncating toward zero).
 * The report's reproducer (kept unchanged below) must give -3 / -1,
 * not -4 / 1.  Neighbouring cases that were already correct (positive
 * operands, a negative divisor, >> logical, comparisons, shifts) keep
 * the fix from being too broad. */
#include <stdio.h>

__asm__(".data\n.balign 4\n.globl tv\ntv:\n"
 ".long (-7)/2\n.long (-7)%2\n.long (-8)>>33\n.long (-7)<2\n.long 1<<3\n");
extern int tv[5];

__asm__(".data\n.balign 4\n.globl tv2\ntv2:\n"
 ".long 7/2\n.long 7%2\n.long (-7)/(-2)\n.long (-7)%(-2)\n"
 ".long 7/(-2)\n.long 7%(-2)\n.long (-8)/2\n.long (-8)%2\n"
 ".long 0/(-5)\n.long 0%(-5)\n");
extern int tv2[10];

/* INT64_MIN: signed division by -1 wraps to INT64_MIN in GAS (and is UB
 * in C, so the fix must guard it rather than divide); % -1 is 0. */
__asm__(".data\n.balign 8\n.globl tvq\ntvq:\n"
 ".quad (-9223372036854775807-1)/(-1)\n"
 ".quad (-9223372036854775807-1)%(-1)\n"
 ".quad (-9223372036854775807-1)/2\n"
 ".quad (-9223372036854775807-1)%3\n");
extern long long tvq[4];

int main(void)
{
    for (int i = 0; i < 5; i++)
        printf("%d\n", tv[i]);
    for (int i = 0; i < 10; i++)
        printf("%d\n", tv2[i]);
    for (int i = 0; i < 4; i++)
        printf("%lld\n", tvq[i]);
    return 0;
}
