# A constant integer added to `float _Complex` is rounded twice (through double)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `gen_complex_float_arith`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A constant integer operand is converted to double and then to float. C converts it once.

## Reproducer
Program: `out/ll.c`.

    __attribute__((noinline)) void f(float _Complex z) {
      float _Complex r = z + 0x20000020000001LL;
      printf("%.20g %g\n", (double)__real__ r, (double)__imag__ r);
    }
    /* f(0) */

    hosts:   9007200328482816 0
    tcc -O0: 9007199254740992 0

Judge verdict "o0" (front end); -O1 and -O2 print the same as -O0 (`tcc_run`, claude-opus-5-5).

## Root cause
Pass: none (front end).
source/frontend/gen/op/complex.c: complex_const_components, line 551 (`CCC_CVT_I`) and 595 (`(float)rv`), reached from
gen_complex_float_arith line 1011/1013 (pass: front end).

The comment above the macro (line 549-550) calls the rounding through double intended; C11 6.3.1.4 converts an integer to
`float` in one rounding, and gcc and clang do so. 0x20000020000001 rounds to 2^53 + 2^29 in double, which is a tie
for float and rounds to even (2^53); the exact value rounds up to 2^53 + 2^30.

Missing condition: an integer constant must be converted to the element type in one rounding.

## Regression lock
none

## Likely fix
For `bt == VT_FLOAT`, cast the int64/uint64 value straight to float.

**Fix complexity:** S
