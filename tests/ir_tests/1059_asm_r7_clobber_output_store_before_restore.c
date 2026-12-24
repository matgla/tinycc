/* docs/bugs/asm-r7-clobber-output-store-before-restore.md:
 * In a function with a frame pointer (alloca here), an inline asm whose body
 * writes r7 and declares "r7" has its output stores emitted as [r7,#off]
 * BEFORE the epilogue restores r7: the store goes to an address based on the
 * clobbered value (a wild store) and out[1] keeps 0.  Expected: 1 5.
 * Registered strictly xfail against that report. */
#include <stdio.h>

__attribute__((noinline)) void use(int *p) { printf("%d ", p[1]); }

__attribute__((noinline)) int f(int n, int *v)
{
#ifdef __arm__
    volatile int *buf = __builtin_alloca(n * sizeof(int));
    int out[2] = {0, 0};
    buf[0] = 5;
    __asm__ volatile("mov %0, %1\n mov r7, #99" : "=&r"(out[1]) : "r"(v[0]) : "r7");
    use(out);
    printf("%d\n", buf[0]);
#else
    int out[2] = {0, 0};
    (void)n;
    out[1] = v[0];
    use(out);
    printf("%d\n", 5);
#endif
    return 0;
}

int main(void)
{
    int v[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    return f(4, v);
}