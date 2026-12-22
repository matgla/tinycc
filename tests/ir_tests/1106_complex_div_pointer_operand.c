/* docs/bugs/complex-div-pointer-operand-wrong.md:
 * Complex division of an operand read through a pointer divides the
 * wrong values: the backend splits a dereferenced operand as if the
 * pointer register held the value itself (and, for doubles, addresses
 * the imaginary half at offset 0 instead of +8). */
#include <stdio.h>
#include <complex.h>

typedef __complex__ double cd;
typedef __complex__ float cf;

static cd h2 = 1 - 1 * I;
static cf hf = 1 - 1 * I;

__attribute__((noinline)) cd dv(cd a, cd *p)
{
    return a / *p;
}

__attribute__((noinline)) cd dv2(cd *p, cd h)
{
    return *p / h;
}

__attribute__((noinline)) cd dv_global(cd *p)
{
    return *p / h2;
}

__attribute__((noinline)) cf fv(cf a, cf *p)
{
    return a / *p;
}

__attribute__((noinline)) cf fv2(cf *p, cf h)
{
    return *p / h;
}

__attribute__((noinline)) cf fv_global(cf *p)
{
    return *p / hf;
}

/* Both operands read through a pointer. */
__attribute__((noinline)) cd dv_both(cd *p, cd *q)
{
    return *p / *q;
}

__attribute__((noinline)) cf fv_both(cf *p, cf *q)
{
    return *p / *q;
}

/* Controls: plain divisions with no pointer operand. */
__attribute__((noinline)) cd d_plain(cd a, cd b)
{
    return a / b;
}

__attribute__((noinline)) cf f_plain(cf a, cf b)
{
    return a / b;
}

int main(void)
{
    cd x = 1 + 2 * I, y = 1 - 1 * I;
    cd r = dv(x, &y);
    printf("%g %g\n", creal(r), cimag(r));
    r = dv2(&x, y);
    printf("%g %g\n", creal(r), cimag(r));
    r = dv_global(&x);
    printf("%g %g\n", creal(r), cimag(r));
    r = dv_both(&x, &y);
    printf("%g %g\n", creal(r), cimag(r));
    r = d_plain(x, y);
    printf("%g %g\n", creal(r), cimag(r));

    cf fx = 1 + 2 * I, fy = 1 - 1 * I;
    cf fr = fv(fx, &fy);
    printf("%g %g\n", (double)crealf(fr), (double)cimagf(fr));
    fr = fv2(&fx, fy);
    printf("%g %g\n", (double)crealf(fr), (double)cimagf(fr));
    fr = fv_global(&fx);
    printf("%g %g\n", (double)crealf(fr), (double)cimagf(fr));
    fr = fv_both(&fx, &fy);
    printf("%g %g\n", (double)crealf(fr), (double)cimagf(fr));
    fr = f_plain(fx, fy);
    printf("%g %g\n", (double)crealf(fr), (double)cimagf(fr));
    return 0;
}
