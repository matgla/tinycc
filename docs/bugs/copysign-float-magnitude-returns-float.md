# `__builtin_copysign` with a `float` first argument returns `float`, not `double`

**Status:** open · **Severity:** correctness (wrong type and value, every level; front end) · **Found:** 2026-12-13 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__builtin_copysign` is `double copysign(double, double)`. tcc picks the float form from the first argument's type,
so `sizeof` is 4 and arithmetic on the result is done in float.

## Reproducer
`out/c.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int sz(float a, double b) { return (int)sizeof(__builtin_copysign(a, b)); }
__attribute__((noinline)) double mul(float a, double s, float b) { return __builtin_copysign(a, s) * b; }
__attribute__((noinline)) double mulc(float b) { return __builtin_copysign(1.1f, -1.0) * b; }
int main(void) {
  printf("%d\n", sz(1.0f, 2.0));
  printf("%.17g\n", mul(1.1f, -1.0, 3.3f));
  printf("%.17g\n", mulc(3.3f));
  return 0;
}
```
| | output |
|---|---|
| hosts | `8`, `-3.6300000262260426`, `-3.6300000262260426` |
| tcc -O0, -O1, -O2, -Os | `4`, `-3.630000114440918`, `-3.630000114440918` |

Judge: `o0`.

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp.c:461, `unary_builtin_fp`:
`is_float = (arg_bt == VT_FLOAT) || (tok1 == TOK_builtin_copysignf)`. It drives both the constant fold (line 465)
and the runtime call (lines 494, 521).

Missing condition: the result type of `__builtin_copysign` is double whatever the argument types are.

## Regression lock
none

## Likely fix
`is_float = tok1 == TOK_builtin_copysignf;`. (`isinf` / `isnan` use the argument type too, but return int, so it does
not show there.)

**Fix complexity:** S
