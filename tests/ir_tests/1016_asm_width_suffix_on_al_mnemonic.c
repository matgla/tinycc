/* Regression test for docs/bugs/asm-width-suffix-on-al-ending-mnemonic-rejected.md:
 * a mnemonic ending in the letters of a condition name (umlal/smlal end in "al")
 * carrying a width suffix (.w) was split as base + condition ("uml" + AL), and
 * "uml" is no instruction, so the compiler rejected the asm with
 * "known instruction expected".  GNU as assembles umlal.w / smlal.w fine. */
#include <stdio.h>

/* The report's reproducer (out/a4.c). */
__attribute__((noinline)) unsigned f_umlal_w(unsigned x, unsigned y)
{
    unsigned lo = 1, hi = 0;
#ifdef __arm__
    __asm__ volatile("umlal.w %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(x), "r"(y));
#else
    lo += x * y; /* what umlal computes */
#endif
    return lo;
}

/* The same with smlal.w (out/a5.c). */
__attribute__((noinline)) int f_smlal_w(int x, int y)
{
    int lo = 1, hi = 0;
#ifdef __arm__
    __asm__ volatile("smlal.w %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(x), "r"(y));
#else
    lo += x * y; /* what smlal computes */
#endif
    return lo;
}

/* Neighbouring cases the fix must keep working.  The plain mnemonic (no width
 * suffix) was already accepted.  lsls.w is a predefined mnemonic that also ends
 * in the letters of a condition ("ls"): it assembled correctly before (its
 * "ls" split left an invalid 2-char base) and must keep working. */
__attribute__((noinline)) unsigned f_umlal_plain(unsigned x, unsigned y)
{
    unsigned lo = 1, hi = 0;
#ifdef __arm__
    __asm__ volatile("umlal %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(x), "r"(y));
#else
    lo += x * y;
#endif
    return lo;
}

__attribute__((noinline)) unsigned f_lsls_w(unsigned x)
{
    unsigned r;
#ifdef __arm__
    __asm__ volatile("lsls.w %0, %1, #3" : "=&r"(r) : "r"(x));
#else
    r = x << 3;
#endif
    return r;
}

int main(void)
{
    printf("%u\n", f_umlal_w(2, 3));     /* 1 + 2*3 = 7 */
    printf("%d\n", f_smlal_w(2, 3));     /* 1 + 2*3 = 7 */
    printf("%u\n", f_umlal_plain(2, 3)); /* 1 + 2*3 = 7 */
    printf("%u\n", f_lsls_w(5));         /* 5 << 3 = 40 */
    return 0;
}
