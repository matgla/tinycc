/* docs/bugs/asm-output-store-scratch-clobbers-pending-output.md:
 * The epilogue of asm_gen_code stores the outputs back one by one; a store to
 * a global materializes the global's address through a scratch register that
 * the sequencing loop never excluded, so it can still hold a LATER output's
 * value.  Expected: 1 2 3 4 5 6 11 12 100 7 */
#include <stdio.h>

/* Report reproducer: six "=r" outputs stored to globals. */
int g1, g2, g3, g4, g5, g6;
__attribute__((noinline)) void six_outputs(void)
{
#ifdef __arm__
    __asm__ volatile("movs %0,#1\n movs %1,#2\n movs %2,#3\n movs %3,#4\n movs %4,#5\n movs %5,#6"
                     : "=r"(g1), "=r"(g2), "=r"(g3), "=r"(g4), "=r"(g5), "=r"(g6));
#else
    g1 = 1;
    g2 = 2;
    g3 = 3;
    g4 = 4;
    g5 = 5;
    g6 = 6;
#endif
}

/* Neighbouring case the fix must keep: two register-held inputs stored to
 * globals (was already correct). */
int h1, h2;
__attribute__((noinline)) void two_outputs(int a, int b)
{
#ifdef __arm__
    __asm__ volatile("movs %0,%2\n movs %1,%3" : "=r"(h1), "=r"(h2) : "r"(a), "r"(b));
#else
    h1 = a;
    h2 = b;
#endif
}

/* Neighbouring case the fix must keep: one output to a global and one to a
 * local (register home) stored together. */
int k1;
__attribute__((noinline)) int mixed_output(int a)
{
    int out;
#ifdef __arm__
    __asm__ volatile("movs %0,#7\n movs %1,%2" : "=&r"(k1), "=&r"(out) : "r"(a));
#else
    k1 = 7;
    out = a;
#endif
    return out;
}

int main(void)
{
    six_outputs();
    printf("%d %d %d %d %d %d ", g1, g2, g3, g4, g5, g6);
    two_outputs(11, 12);
    printf("%d %d ", h1, h2);
    int m = mixed_output(100);
    printf("%d %d\n", m, k1);
    return 0;
}
