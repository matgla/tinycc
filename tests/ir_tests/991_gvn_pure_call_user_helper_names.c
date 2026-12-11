/* Regression: ssa:gvn's pure-call CSE decides a call is repeatable from the
 * callee's NAME alone (gvn_pure_callee -> tcc_ir_is_pure_aeabi /
 * ir_opt_is_pure_helper_name).  A function this translation unit defines is not
 * the library's helper: its side effects and its memory reads are real, and a
 * second call may not reuse the first.  A `static int isnan(int)` is legal C
 * when <math.h> is not included. */
#include <stdio.h>

#define NI __attribute__((noinline))

int g;

/* named like the math.h helper, and like its __isnan spelling */
static NI int isnan(int x)
{
    g = g * 3 + x;
    return g;
}

static NI int __isnan(int x)
{
    return g + x;
}

/* named like a soft-float helper, external linkage, defined before its caller */
NI int __aeabi_fadd(int x)
{
    g = g + x;
    return g;
}

NI int f1(int a)
{
    int r1 = isnan(a);
    int r2 = isnan(a);
    return r1 * 100 + r2;
}

NI int f2(int a)
{
    int r1 = __isnan(a);
    g = 100;
    int r2 = __isnan(a);
    return r1 * 1000 + r2;
}

NI int f3(int a)
{
    int r1 = __aeabi_fadd(a);
    int r2 = __aeabi_fadd(a);
    return r1 * 10 + r2;
}

int main(void)
{
    g = 0;
    printf("%d\n", f1(5)); /* 520: two calls, g = 5 then 20 */
    g = 7;
    printf("%d\n", f2(1)); /* 8101: the callee reads g, which is written between */
    g = 0;
    printf("%d\n", f3(2)); /* 24: two calls, g = 2 then 4 */
    return 0;
}
