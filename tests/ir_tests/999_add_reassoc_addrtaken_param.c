/* add_reassoc must not forward an add across a store/call that writes an
 * address-taken parameter (docs/bugs/add-reassoc-address-taken-param.md):
 * t = x + 1; setx(&x); r = t + 2  may not become r = x + 3, reading x after
 * the callee changed it. Neighbouring cases keep the forwarding alive where
 * it is correct. */
#include <stdio.h>

__attribute__((noinline)) void setx(int *q) { *q += 3; }

/* reproducer: the report's program */
__attribute__((noinline)) int f_param(int x)
{
    int t = x + 1;
    setx(&x);
    int r = t + 2;
    return r * 100 + x;
}

/* same shape, nothing writes x in the gap: the fold is correct here */
__attribute__((noinline)) int f_clean(int x)
{
    int t = x + 1;
    int r = t + 2;
    return r * 100 + x;
}

/* the address-taken parameter is not the one the chain reads: fold stays correct */
__attribute__((noinline)) int f_other(int x, int y)
{
    int t = x + 1;
    setx(&y);
    int r = t + 2;
    return r * 100 + x;
}

/* address-taken local VAR in the chain: guarded already, must stay guarded */
__attribute__((noinline)) int f_local(int x)
{
    int v = x;
    int t = v + 1;
    setx(&v);
    int r = t + 2;
    return r * 100 + v;
}

/* SUB variant of the reproducer: t = x - 1 ... r = t - 2 -> x - 3 */
__attribute__((noinline)) int f_sub(int x)
{
    int t = x - 1;
    setx(&x);
    int r = t - 2;
    return r * 100 + x;
}

int main(void)
{
    printf("%d %d %d %d %d\n", f_param(1), f_clean(1), f_other(1, 9),
           f_local(1), f_sub(1));
    return 0;
}