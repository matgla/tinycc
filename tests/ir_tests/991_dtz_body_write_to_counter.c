/* dtz must not rewrite a count-up loop whose body assigns the counter:
 * the countdown rewrite exits at i == 0, so a body write like `i = 7`
 * changes the trip count (docs/bugs/dtz-ignores-write-to-counter-in-body.md). */
#include <stdio.h>

volatile int g;

__attribute__((noinline)) int h(int x) { return x + 1; }

/* f(3): trips i = 0,1,2, then s == 3 sets i = 7; trips 7,8,9 -> 6 trips -> s = 6.
 * A decrement-to-zero rewrite would exit at i == 0 instead and give 10. */
__attribute__((noinline)) int f(int k)
{
    int i, s = 0;
    for (i = 0; i < 10; ++i) { if (s == k) i = 7; s += h(0); g++; }
    return s;
}

/* Same shape but the body write goes through a += form (non-constant src2):
 * still a second definition of the counter, still must not be rewritten.
 * Trips i = 0,1,2,3 (s reaches 3); trip i=3 sets i += 5 -> i = 8, ++i -> 9;
 * trip i=9 is the last -> 5 trips -> s = 5. */
__attribute__((noinline)) int g2(int k, int d)
{
    int i, s = 0;
    for (i = 0; i < 10; ++i) { if (s == k) i += d; s += h(0); g++; }
    return s;
}

/* The plain count-up loop with no body write must still be rewritten:
 * result must stay correct at every -O level. */
__attribute__((noinline)) int plain(int n)
{
    int i, s = 0;
    for (i = 0; i < n; ++i) { s += h(0); g++; }
    return s;
}

/* The body write goes through an address-taken pointer: the counter's slot
 * is written by a STORE whose lvalue destination names the counter, which
 * the countdown rewrite must also see (same bug, memory shape). */
__attribute__((noinline)) int f_addr(int k)
{
    int i, s = 0;
    int *p = &i;
    for (i = 0; i < 10; ++i) { if (s == k) *p = 7; s += h(0); g++; }
    return s;
}

/* Counter written only after the loop: the loop itself is still a pure
 * count-up, the rewrite must stay valid. */
__attribute__((noinline)) int write_after(int n)
{
    int i, s = 0;
    for (i = 0; i < n; ++i) { s += h(0); g++; }
    i = 42;
    return s + i;
}

int main(void)
{
    printf("%d\n", f(3));      /* 6 */
    printf("%d\n", g2(3, 5));  /* 5 */
    printf("%d\n", plain(4));  /* 4 */
    printf("%d\n", f_addr(3)); /* 6 */
    printf("%d\n", write_after(3)); /* 3 + 42 = 45 */
    return 0;
}