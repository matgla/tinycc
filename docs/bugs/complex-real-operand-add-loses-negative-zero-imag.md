# Real +/- `_Complex` computes the imaginary part as `0 op im` and loses the sign of zero

**Status:** open · **Severity:** correctness (miscompile, signed zero) · **Found:** 2026-12-08 (Sonnet review of `gen_complex_float_arith`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A real operand of complex `+`/`-` is treated as `x + 0.0i`. C Annex G (and gcc, clang) leave the imaginary part of the
complex operand alone (`x + z`, `z + x`) or negate it (`x - z`). With 0.0 added, `-0.0` becomes `+0.0`.

## Reproducer
Program: `out/sz.c`.

    double _Complex z; __real__ z = 1.0; __imag__ z = -0.0;   /* passed with x = 2.0 to a noinline f */
    a = x + z; b = z + x; c = x - z;   /* print __real__, __imag__ of each; repeated with __imag__ z = 0.0 */

    hosts:   3 -0 | 3 -0 | 1 0 | 3 0 | 3 0 | 1 -0
    tcc -O0: 3 0  | 3 0  | 1 0 | 3 0 | 3 0 | 1 0

Judge verdict "o0" (front end); -O1 and -O2 print the same as -O0 (`tcc_run`, claude-opus-5-5).

## Root cause
Pass: none (front end).
source/frontend/gen/op/complex.c: gen_complex_float_arith, lines 1102-1127 (pass: front end). A real operand pushes a
zero imaginary constant and still runs `gen_op(op)`. The constant fold (lines 1029, 1041) adds the same zero, by reading.

Missing condition: when one operand is real, the result's imaginary part must be the other's imaginary part (negated for
`real - complex`), with no arithmetic on a zero.

## Regression lock
none

## Likely fix
In both paths: copy the complex operand's imaginary part, or negate it (a real negation, not `0 - im`) for `real - z`.

**Fix complexity:** S
