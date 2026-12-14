# `__builtin_creal/cimag/conj` use the argument's own type, not the parameter's

**Status:** open · **Severity:** correctness (miscompile, rejects-valid) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__builtin_creal(7)` is the `int` 7 (printed with `%g`: garbage). `__builtin_cimag` of a `_Complex float` is a `float`. `__builtin_conj(2.0)` is refused with `__builtin_conj expects a complex argument` (`out/v1.c`, every level; gcc and clang build it).

## Reproducer
`out/c1.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
__attribute__((noinline)) void cr(int x, _Complex float f){ printf("%g\n", __builtin_creal(x) / 2); printf("%d %d\n", (int)sizeof(__builtin_cimag(f)), (int)sizeof(__builtin_cimagf(x))); printf("%.17g\n", __builtin_creal(f) / 3); }
__attribute__((noinline)) void ex(double d, long long v, signed char c){ printf("%d\n", __builtin_expect(d, 0) ? 1 : 0); printf("%d %d\n", (int)sizeof(__builtin_expect(c, 0)), (int)sizeof(__builtin_expect(v, 0))); }
int main(void){ cr(7, __builtin_complex(1.0f, 0.0f)); ex(0.5, 1, 1); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `3.5 / 8 4 / 0.33333333333333331 / 0 / 4 4` |
| tcc -O0, -O1, -O2, -Os | `1.31663e-231` (garbage, differs per level) ` / 4 4 / 0.3333333432674408 / 1 / 1 8` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 1061-1212: `parse_builtin_params(0, "e")` with no `gen_assign_cast` to the parameter type (the abs family at lines 573 and 607 does it). `out/cv.c` is the one-line case. The last two output lines are `builtin-expect-arguments-not-converted-to-long.md`.
Missing condition: the argument is converted to the builtin's `_Complex float/double/long double` parameter first.

## Regression lock
none

## Likely fix
Convert after parsing, then extract the part; drop the non-complex special cases.

**Fix complexity:** S
