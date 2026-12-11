# __builtin_fpclassify with a non-constant operand always yields 0 (every level)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp2`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a non-constant operand `__builtin_fpclassify(nan, inf, normal, subnormal, zero, x)` is replaced by the constant 0
with only a warning (silenced by -w), so every class reads as the first argument. Found through `out/d.c`
(judged `o0`).

## Reproducer
`out/fpc.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int fc(double a) { return __builtin_fpclassify(0, 1, 4, 3, 2, a); }
int main(void) {
  printf("%d %d %d\n", fc(1.0), fc(0.0), fc(__builtin_inf()));
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc -O0, clang -O2) | `4 2 1` |
| tcc -O0, -O1, -O2, -Os | `0 0 0` |

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp2.c, `unary_builtin_fp2`, case `TOK_builtin_fpclassify`,
runtime branch lines 979-991: `tcc_warning(...); vtop--; vpushi(0);`. It even ignores the caller's class values.
Missing condition: a runtime classification of the operand.

## Regression lock
none

## Likely fix
Lower to the exponent/mantissa tests (exp == max: mant ? nan : inf; exp == 0: mant ? subnormal : zero; else normal)
selecting among the five argument values, or call a runtime helper and map its result; at least make it an error
instead of a silent 0.

**Fix complexity:** M
