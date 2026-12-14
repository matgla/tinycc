# `_Complex char/short` + - * / return the wrong parts

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of gen_op_impl) · **Reported by:** claude-sonnet-5-5

## Summary

Arithmetic on two `_Complex short` (or `char`) values returns garbage: `a + b` gives `a` for short, `-5 30` for (-5+30i)+(-1+20i); `a * b` gives `0 0`; char `+` gives `251 30`; mixed short/int complex gives a wrong imaginary part.
The same operations on `_Complex int/long` are right. Wrong at -O0; other levels not run separately.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) short _Complex f(short _Complex a, short _Complex b) { return a + b; }
int main(void)
{
  short _Complex a, b; __real__ a = -5; __imag__ a = 30; __real__ b = -1; __imag__ b = 20;
  short _Complex r = f(a, b); printf("%d %d\n", (int)__real__ r, (int)__imag__ r); return 0;
}
```

Hosts `-6 50`, tcc -O0 `-5 30`. Programs: `out/k1.c`, `out/l1.c` (short +), `l2.c` (*), `l3.c` (char +), `l7.c` (-), `l8.c` (/), `k3.c` (short - int complex), `i1.c`.

## Root cause

source/frontend/gen/op/op.c:gen_op_impl line 1152 hands narrow complex operands to gen_complex_int_arith (complex.c:341), which computes an int-wide result (elem_size 4) into a 2*elem_size slot; the result keeps/gets a narrow `_Complex short` type
and is then read at the narrow stride (or the result is never converted back). Not fully traced; the IR fault is in complex.c, called from this line.

Missing condition: the result of the arithmetic on narrow complex operands must have the type of the common (promoted) complex element, or be narrowed component-wise, before it is used as an object of the operand type.
(k4.c is the known complex-conversion-through-pointer-reads-real-twice.)

## Likely fix

Give the result the `_Complex int` type, so that the following cast to the narrow type converts it, or narrow each component with a store through the narrow stride.

**Fix complexity:** M
