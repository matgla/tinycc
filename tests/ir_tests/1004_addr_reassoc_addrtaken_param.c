/* ssa:addr_reassoc must not treat an address-taken parameter as unchanging
 * across a call that writes it (docs/bugs/addr-reassoc-address-taken-param.md):
 * p[x+1], p[x+2] before and after setx(&x) may not all read one base built
 * before the call.  Neighbouring cases keep the reassociation alive where it
 * is correct. */
#include <stdio.h>

__attribute__((noinline)) void setx(int *q) { *q += 3; }
__attribute__((noinline)) void setp(int **q) { *q += 3; }

/* reproducer: the index written through &x */
__attribute__((noinline)) int f_idx(int *p, int x)
{
    int s = p[x + 1] + p[x + 2];
    setx(&x); /* x is now 5 */
    s += p[x + 1] + p[x + 2];
    return s;
}

/* reproducer variant: the base written through &p */
__attribute__((noinline)) int f_base(int *p, int x)
{
    int s = p[x + 1] + p[x + 2];
    setp(&p); /* p is now p + 3 */
    s += p[x + 1] + p[x + 2];
    return s;
}

/* stores through an address-taken index parameter */
__attribute__((noinline)) int f_store(int *p, int x)
{
    p[x + 1] = 7;
    p[x + 2] = 9;
    setx(&x);
    p[x + 1] = 4;
    p[x + 2] = 6;
    return p[6] + p[7];
}

/* nothing writes the parameter in the gap: the reassociation is correct */
__attribute__((noinline)) int f_clean(int *p, int x)
{
    int s = p[x + 1] + p[x + 2];
    s += p[x + 1] + p[x + 2];
    return s;
}

/* the address-taken parameter is not one of the group's: reassociation stays */
__attribute__((noinline)) int f_other(int *p, int x, int y)
{
    int s = p[x + 1] + p[x + 2];
    setx(&y); /* y changes, x and p do not */
    s += p[x + 1] + p[x + 2];
    return s;
}

int main(void)
{
    int a[100], b[100];
    for (int i = 0; i < 100; i++)
        a[i] = b[i] = i * i + 3;
    /* one statement per call: f_store writes into b, the others read a */
    int r_idx = f_idx(a, 2);
    int r_base = f_base(a, 2);
    int r_store = f_store(b, 2);
    int r_clean = f_clean(a, 2);
    int r_other = f_other(a, 2, 9);
    printf("%d %d %d %d %d\n", r_idx, r_base, r_store, r_clean, r_other);
    return 0;
}