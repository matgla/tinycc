# `+`/`-` on `long double _Complex` gives a result of type `double _Complex`

**Status:** open · **Severity:** correctness (miscompile: wrong type, `_Generic` selects the wrong branch) · **Found:** 2026-12-08 (Sonnet review of `gen_complex_float_arith`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
On ARM, long double is double plus a type flag. The result type of complex `+`/`-` is built from `VT_BTYPE` alone, so
the flag is lost. The common type of `double _Complex` and `long double` is lost the same way.

## Reproducer
Program: `out/ld.c`.

    #define K(e) _Generic((e), long double _Complex: 1, double _Complex: 2, float _Complex: 3, default: 0)
    /* long double _Complex z; long double x; double _Complex d; */
    printf K(z + z), K(z - x), K(d + x)

    hosts:   1 1 1
    tcc -O0: 2 2 2

Judge verdict "o0" (front end); -O1 and -O2 print the same as -O0 (`tcc_run`, claude-opus-5-5).

## Root cause
Pass: none (front end). On ARM a long double is `VT_DOUBLE | VT_LONG` (`VT_LDOUBLE_T`, source/include/tcc.h:3239), and
`VT_LONG` is outside `VT_BTYPE`.
source/frontend/gen/op/complex.c: gen_complex_float_arith, line 988 (`bt` keeps only `VT_BTYPE`, taken from the complex
operand) and line 1146 (`result.type.t = bt | VT_COMPLEX`) (pass: front end).

Missing condition: the result type must be the common type of both operands, including the long double flag.

## Regression lock
none

## Likely fix
Carry the long double flag into the result type when either operand has it (runtime path and constant path at 1018/1045).
The conversion of equal-sized operands in gen_op_impl does not do this. Check `*` and `/` too (not tested).

**Fix complexity:** S
