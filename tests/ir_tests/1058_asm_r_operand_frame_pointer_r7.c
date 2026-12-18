/* docs/bugs/asm-r-operand-allocated-to-frame-pointer-r7.md:
 * In a function with a frame pointer (here, alloca), an asm with enough
 * register operands gets r7 for one of them.  The prologue pushes r7 and the
 * operand loads write it, but the output store `str rX,[r7,#off]` runs before
 * r7 is restored, so it lands at an address based on the operand value and
 * the output variable keeps its old value.  Expected: 28 5 / 28 0. */
#include <stdio.h>

__attribute__((noinline)) void use(int *p) { printf("%d ", p[1]); }

/* Report reproducer: one "=&r" output plus seven "r" inputs in a function
 * with a frame pointer (alloca). */
__attribute__((noinline)) int f_fp(int n, int *v)
{
#ifdef __arm__
    volatile int *buf = __builtin_alloca(n * sizeof(int));
    int out[2] = {0, 0};
    buf[0] = 5;
    __asm__ volatile("add.w %0,%1,%2\n add.w %0,%0,%3\n add.w %0,%0,%4\n add.w %0,%0,%5\n add.w %0,%0,%6\n add.w %0,%0,%7"
                     : "=&r"(out[1])
                     : "r"(v[0]), "r"(v[1]), "r"(v[2]), "r"(v[3]), "r"(v[4]), "r"(v[5]), "r"(v[6]));
    use(out);
    printf("%d\n", buf[0]);
#else
    int out[2] = {0, 0};
    (void)n;
    out[1] = v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6];
    use(out);
    printf("%d\n", 5);
#endif
    return 0;
}

/* Neighbouring case the fix must keep: the same eight register operands in a
 * function WITHOUT a frame pointer, where r7 is an ordinary allocatable
 * register and the output stores are SP-relative. */
__attribute__((noinline)) int f_nofp(int n, int *v)
{
#ifdef __arm__
    int out[2] = {0, 0};
    (void)n;
    __asm__ volatile("add.w %0,%1,%2\n add.w %0,%0,%3\n add.w %0,%0,%4\n add.w %0,%0,%5\n add.w %0,%0,%6\n add.w %0,%0,%7"
                     : "=&r"(out[1])
                     : "r"(v[0]), "r"(v[1]), "r"(v[2]), "r"(v[3]), "r"(v[4]), "r"(v[5]), "r"(v[6]));
    use(out);
    printf("%d\n", out[0]);
#else
    int out[2] = {0, 0};
    (void)n;
    out[1] = v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6];
    use(out);
    printf("%d\n", out[0]);
#endif
    return 0;
}

int main(void)
{
    int v[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    f_fp(4, v);
    f_nofp(4, v);
    return 0;
}