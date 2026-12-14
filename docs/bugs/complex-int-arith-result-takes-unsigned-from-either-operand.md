# Complex integer arithmetic makes the result unsigned if either operand is unsigned

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of gen_complex_int_arith) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`int _Complex z + (unsigned char)1` (also unsigned short, unsigned bit-field, _Bool) has type `unsigned _Complex`, though the
operand promotes to `int`. Later widening, division and int-to-double conversion treat negative parts as huge.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(int _Complex z, unsigned char c)
{
  long long r = __real__ (z + c);
  long long i = __imag__ (z + c);
  printf("%lld\n", r);
  printf("%lld\n", i);
  int _Complex q = (z + c) / 2;
  printf("%d\n", __real__ q);
  printf("%d\n", __imag__ q);
}
int main(void) { int _Complex z; __real__ z = -20; __imag__ z = -8; f(z, 1); return 0; }
```
Hosts: `-19 -8 -9 -4`. tcc -O0: `4294967277 4294967288 1073741814 1073741820` (judge "o0"; tcc -O1 prints the same).
Programs: `out/a.c`, `out/l.c` (bit-field `unsigned :3` and `unsigned short`).

## Root cause
Pass: none (front end). source/frontend/gen/op/complex.c:360 (`gen_complex_int_arith`):
`is_unsigned = (t1 | t2) & VT_UNSIGNED` is taken before integer promotion and ignores rank.
Missing condition: the signedness of the result must be that of the usual arithmetic conversions of the two element types
(a type narrower than int promotes to signed int; a signed long long absorbs unsigned int).
The long long / unsigned int case follows from the code and was not run. `gen_complex_int_cmp` was not checked.

## Regression lock
none

## Likely fix
Compute the element type with the same routine scalar `gen_op` uses (combine_types) on the two element types.

**Fix complexity:** S
