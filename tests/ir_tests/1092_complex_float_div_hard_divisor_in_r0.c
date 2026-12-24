/* docs/bugs/complex-float-div-hard-divisor-in-r0-clobbered.md:
 * thumb_process_complex_div_hard_mop stages all four operand words through
 * R0 (and R1 for doubles).  When the divisor is a register pair starting in
 * R0 (the result of a previous complex division comes back in r0:r1),
 * loading the dividend's halves into R0 overwrites the divisor's real part
 * before it is moved to s2.  This is the -mfloat-abi=hard counterpart of
 * 1069_complex_div_divisor_in_r0.c (the soft-float path). */
#include <stdio.h>
#include <complex.h>

__attribute__((noinline)) float _Complex f(float _Complex a, float _Complex c, float _Complex d)
{
    return a / (c / d);
}

/* Both operands are division results: (a/b)/(c/d). */
__attribute__((noinline)) float _Complex g(float _Complex a, float _Complex b, float _Complex c, float _Complex d)
{
    return (a / b) / (c / d);
}

/* Control: plain division whose divisor is not held in r0:r1. */
__attribute__((noinline)) float _Complex h(float _Complex a, float _Complex c)
{
    return a / c;
}

__attribute__((noinline)) double _Complex fd(double _Complex a, double _Complex c, double _Complex d)
{
    return a / (c / d);
}

__attribute__((noinline)) double _Complex gd(double _Complex a, double _Complex b, double _Complex c, double _Complex d)
{
    return (a / b) / (c / d);
}

__attribute__((noinline)) double _Complex hd(double _Complex a, double _Complex c)
{
    return a / c;
}

int main(void)
{
    float _Complex r = f(3 + 4 * I, 2 + 1 * I, 1 + 1 * I);
    printf("%g %g\n", (double)crealf(r), (double)cimagf(r));
    r = g(3 + 4 * I, 1 - 2 * I, 2 + 1 * I, 1 + 1 * I);
    printf("%g %g\n", (double)crealf(r), (double)cimagf(r));
    r = h(3 + 4 * I, 2 + 1 * I);
    printf("%g %g\n", (double)crealf(r), (double)cimagf(r));
    double _Complex dr = fd(3 + 4 * I, 2 + 1 * I, 1 + 1 * I);
    printf("%g %g\n", (double)creal(dr), (double)cimag(dr));
    dr = gd(3 + 4 * I, 1 - 2 * I, 2 + 1 * I, 1 + 1 * I);
    printf("%g %g\n", (double)creal(dr), (double)cimag(dr));
    dr = hd(3 + 4 * I, 2 + 1 * I);
    printf("%g %g\n", (double)creal(dr), (double)cimag(dr));
    return 0;
}
