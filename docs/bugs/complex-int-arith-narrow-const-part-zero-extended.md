# `+ - * /` with a constant `_Complex short`/`signed char` operand zero-extends its negative parts

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of gen_complex_int_arith) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A negative part of a signed narrow complex constant is used as 65535 / 255 in arithmetic with a non-constant operand.
The compare path has the same mistake (complex-narrow-const-parts-zero-extended-in-compare.md); this is a separate line.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(int _Complex z)
{
  int _Complex r = z + (short _Complex)(-1 - 2i);
  printf("%d\n", __real__ r); printf("%d\n", __imag__ r);
  r = z * (signed char _Complex)(-3 - 1i);
  printf("%d\n", __real__ r); printf("%d\n", __imag__ r);
}
int main(void) { int _Complex z; __real__ z = 20; __imag__ z = 8; f(z); return 0; }
```
Hosts: `19 6 -52 -44`. tcc -O0: `65555 65542 3020 7124` (judge "o0"); tcc -O1 prints the same. Program: `out/c.c`.

## Root cause
Pass: none (front end). source/frontend/gen/op/complex.c:409-410 (PUSH_COMP): the "sign extension"
`((uint64_t)part_ << (64 - shift_)) >> (64 - shift_)` shifts an unsigned value right, so it extends with zeros.
Missing condition: a constant part of a signed narrow element must be sign-extended from the element width.

## Regression lock
none

## Likely fix
`part_ = (int64_t)((uint64_t)part_ << (64 - shift_)) >> (64 - shift_);`

**Fix complexity:** S
