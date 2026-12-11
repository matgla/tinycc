# __builtin_copysignl passes an integer operand to copysign unconverted (every level)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp2`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
At run time `__builtin_copysignl(a, b)` converts only a `float` operand to double before calling `copysign`. An
integer operand reaches the double helper as raw integer bits (in r0, with whatever is in r1), so the result is
garbage or NaN. Found through `out/d.c` and `out/i.c` (judged `o0`).

## Reproducer
`out/cs_int.c`:
```c
#include <stdio.h>
__attribute__((noinline)) double cs(int a, double b) { return __builtin_copysignl(a, b); }
__attribute__((noinline)) double cs2(int a, int b) { return __builtin_copysignl(a, b); }
int main(void) {
  printf("%g\n", cs(3, -1.0));
  printf("%g\n", cs2(3, -1));
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc -O0, clang -O2) | `-3`, `-3` |
| tcc -O0, -O1, -O2, -Os | `-7.29109e-304`, `nan` |

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp2.c, `unary_builtin_fp2`, case `TOK_builtin_copysignl`:
the runtime path (lines 420-442) casts an operand to double only when it is `VT_FLOAT` (423, 434), then calls
`copysign` (442) with whatever type the operand has (`parse_builtin_params(0, "ee")` does not convert).
Missing condition: both operands are converted to the parameter type (long double, double on ARM) whatever their type.

## Regression lock
none

## Likely fix
Replace the two `VT_FLOAT` tests by a `gen_cast` to double (VT_LDOUBLE_T) of each operand whose basic type is not
already that type.

**Fix complexity:** S
