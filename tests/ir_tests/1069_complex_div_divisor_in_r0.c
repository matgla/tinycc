/* docs/bugs/complex-float-div-divisor-in-r0-clobbered.md:
 * thumb_process_complex_div_mop stages all four operand words through R0.
 * When the divisor is a register pair starting in R0 (the result of a
 * previous complex division comes back in r0:r1), loading the dividend's
 * halves into R0 overwrites the divisor's real part before it is stored. */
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

int main(void)
{
    float _Complex r = f(3 + 4 * I, 2 + 1 * I, 1 + 1 * I);
    printf("%g %g\n", (double)crealf(r), (double)cimagf(r));
    r = g(3 + 4 * I, 1 - 2 * I, 2 + 1 * I, 1 + 1 * I);
    printf("%g %g\n", (double)crealf(r), (double)cimagf(r));
    r = h(3 + 4 * I, 2 + 1 * I);
    printf("%g %g\n", (double)crealf(r), (double)cimagf(r));
    return 0;
}