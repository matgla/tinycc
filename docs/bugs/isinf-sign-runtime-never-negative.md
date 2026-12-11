# __builtin_isinf_sign at run time returns 1 for -inf (every level)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp2`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a non-constant operand `__builtin_isinf_sign(x)` is lowered to a plain call of `isinf`, which returns 0/1, so
-inf gives 1 instead of -1. Found through `out/d.c` (judged `o0`).

## Reproducer
`out/isinfs.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int is(double a) { return __builtin_isinf_sign(a); }
int main(void) {
  printf("%d %d %d\n", is(-__builtin_inf()), is(__builtin_inf()), is(1.0));
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc -O0, clang -O2) | `-1 1 0` |
| tcc -O0, -O1, -O2, -Os | `1 1 0` |

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp2.c, `unary_builtin_fp2`, case `TOK_builtin_isinf_sign`,
runtime branch lines 584-601: `gen_builtin_libcall(TOK___isinf, ...)` only; the comment assumes newlib's `isinf`
returns +1/-1/0. lib/builtin.c:331 `isinf` returns `exp == 0x7FF && mant == 0` (0/1).
Missing condition: the sign of an infinite operand is applied to the result.

## Regression lock
none

## Likely fix
Emit `isinf(x) ? (signbit(x) ? -1 : 1) : 0` (e.g. test the sign bit of the high word), or call a helper that returns
-1/0/1.

**Fix complexity:** S
