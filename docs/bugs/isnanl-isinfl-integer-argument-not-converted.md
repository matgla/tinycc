# `__builtin_isnanl` / `__builtin_isinfl` pass an integer argument to the double helper unconverted

**Status:** open · **Severity:** correctness (wrong code at every level; the cause is in the front end) · **Found:** 2026-12-13 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
These builtins take a `long double` parameter, so an integer argument is converted as for any prototyped call. tcc
hands the raw integer bits to `isnan(double)` / `isinf(double)`.

## Reproducer
`out/d.c` (clang has no `__builtin_isnanl`, so the hosts use `__builtin_isnan((long double)n)`):
```c
#include <stdio.h>
#ifdef __TINYC__
#define NANL(x) __builtin_isnanl(x)
#define INFL(x) __builtin_isinfl(x)
#else
#define NANL(x) __builtin_isnan((long double)(x))
#define INFL(x) __builtin_isinf((long double)(x))
#endif
__attribute__((noinline)) int nl(int n) { return NANL(n) != 0; }
__attribute__((noinline)) int il(int n) { return INFL(n) != 0; }
__attribute__((noinline)) int ill(long long n) { return NANL(n) != 0; }
int main(void) {
  printf("%d\n", nl(-1));
  printf("%d\n", nl(5));
  printf("%d\n", il(0x7ff00000));
  printf("%d\n", ill(-1LL));
  printf("%d\n", ill(0x7ff0000000000001LL));
  return 0;
}
```
| | output |
|---|---|
| hosts | `0 0 0 0 0` |
| tcc -O0, -O1, -O2, -Os | `0 0 0 1 1` |

Judge: `o0`. gcc's own `__builtin_isnanl(int)`, `__builtin_isinfl(int)` and `__builtin_isnanl(long long)` give `0 0 0` for
-1, 0x7ff00000 and -1LL. Same mistake in another builtin: copysignl-integer-operand-passed-unconverted.md (fp2.c).

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp.c, `unary_builtin_fp`, lines 578-592 (isnan) and 425-450
(isinf): the only conversions are float <-> double; an integer operand goes to `gen_builtin_libcall` as it is.
The constant path (lines 359, 538) excludes integers, so a constant argument takes the same route.

Missing condition: the operand must be converted to the builtin's parameter type before the helper call.

## Regression lock
none

## Likely fix
`gen_cast` to double (float for the `f` forms) when the operand is not already that type. The type-generic
`__builtin_isnan` / `__builtin_isinf` should diagnose an integer argument, as gcc does.

**Fix complexity:** S
