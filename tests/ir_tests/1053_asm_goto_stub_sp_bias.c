/* docs/bugs/asm-goto-stubs-zero-sp-bias.md: an `asm goto` with outputs, a
 * reachable label stub and a non-empty saved_regset must store the outputs
 * with the prolog's SP bias on EVERY edge: the first stub used to clear
 * asm_save_sp_bias, so later stubs and the fall-through stored SP-relative
 * outputs (frame slots, since the addresses are taken below) without the
 * 4 * popcount(saved_regset) bias, clobbering the saved registers and
 * leaving the output unwritten. */
#include <stdio.h>

#if defined(__arm__) || defined(__thumb__)
/* the callee-saved clobbers force the asm prolog to save r4/r5 (STMDB
 * SP!, {r4, r5}), i.e. a non-empty saved_regset: the SP the output stores
 * compute against is 8 bytes below the frame's reference */
#define FT_ASM                                              \
    asm goto(                                               \
        "cmp %[t], #0\n\t"                                  \
        "mov %[o], #77\n\t"                                 \
        "beq 1f\n\t"                                        \
        "mov %[o], #88\n\t"                                 \
        "b %l[L]\n"                                         \
        "1:\n"                                              \
        : [o] "=r"(out) : [t] "r"(take) : "r4", "r5", "cc"  \
        : L)
#define TWO_ASM                                             \
    asm goto(                                               \
        "cmp %[t], #0\n\t"                                  \
        "mov %[a], #10\n\t"                                 \
        "mov %[b], #20\n\t"                                 \
        "beq %l[L1]\n\t"                                    \
        "mov %[a], #12\n\t"                                 \
        "mov %[b], #22\n\t"                                 \
        "cmp %[t], #1\n\t"                                  \
        "beq %l[L2]\n\t"                                    \
        "mov %[a], #14\n\t"                                 \
        "mov %[b], #24\n"                                   \
        : [a] "=&r"(a), [b] "=&r"(b)                        \
        : [t] "r"(take) : "r4", "r5", "cc"                  \
        : L1, L2)
#define CTL_ASM                                             \
    __asm__ volatile(                                       \
        "cmp %[t], #0\n\t"                                  \
        "mov %[o], #77\n\t"                                 \
        "bne 1f\n\t"                                        \
        "mov %[o], #88\n"                                   \
        "1:\n"                                              \
        : [o] "=r"(out) : [t] "r"(take) : "r4", "r5", "cc")
#else
#define FT_ASM                                                      \
    asm goto(                                                       \
        "cmpl $0, %[t]\n\t"                                          \
        "movl $77, %[o]\n\t"                                         \
        "je 1f\n\t"                                                  \
        "movl $88, %[o]\n\t"                                         \
        "jmp %l[L]\n"                                                \
        "1:\n"                                                       \
        : [o] "=r"(out) : [t] "r"(take) : "cc"                      \
        : L)
#define TWO_ASM                                                     \
    asm goto(                                                       \
        "cmpl $0, %[t]\n\t"                                          \
        "movl $10, %[a]\n\t"                                         \
        "movl $20, %[b]\n\t"                                         \
        "je %l[L1]\n\t"                                              \
        "movl $12, %[a]\n\t"                                         \
        "movl $22, %[b]\n\t"                                         \
        "cmpl $1, %[t]\n\t"                                          \
        "je %l[L2]\n\t"                                              \
        "movl $14, %[a]\n\t"                                         \
        "movl $24, %[b]\n"                                           \
        : [a] "=&r"(a), [b] "=&r"(b) : [t] "r"(take) : "cc"          \
        : L1, L2)
#define CTL_ASM                                                     \
    __asm__ volatile(                                               \
        "cmpl $0, %[t]\n\t"                                          \
        "movl $77, %[o]\n\t"                                         \
        "jne 1f\n\t"                                                 \
        "movl $88, %[o]\n"                                           \
        "1:\n"                                                       \
        : [o] "=r"(out) : [t] "r"(take) : "cc")
#endif

__attribute__((noinline))
static void sink(int *p) { (void)p; }

/* one reachable label: fall-through edge and the branch edge */
__attribute__((noinline))
static int test_ft(int take) {
    int out = 11;
    int dummy = 99;
    sink(&out);
    sink(&dummy);
    FT_ASM;
    printf("ft: out=%d dummy=%d\n", out, dummy);
    return out;
L:
    printf("br: out=%d dummy=%d\n", out, dummy);
    return out;
}

/* two reachable labels plus a fall-through: the second stub and the
 * fall-through both begin after the first stub already ran */
__attribute__((noinline))
static void test_two(int take) {
    int a = 1;
    int b = 10;
    sink(&a);
    sink(&b);
    TWO_ASM;
    printf("ft: a=%d b=%d\n", a, b);
    return;
L1:
    printf("L1: a=%d b=%d\n", a, b);
    return;
L2:
    printf("L2: a=%d b=%d\n", a, b);
    return;
}

/* control: the same statement shape without a label (no stubs) was correct
 * before and must stay correct */
__attribute__((noinline))
static int test_ctl(int take) {
    int out = 11;
    int dummy = 99;
    sink(&out);
    sink(&dummy);
    CTL_ASM;
    printf("ctl: out=%d dummy=%d\n", out, dummy);
    return out + dummy;
}

int main(void) {
    test_ft(0);
    test_ft(1);
    test_two(0);
    test_two(1);
    test_two(2);
    test_ctl(0);
    test_ctl(1);
    return 0;
}
