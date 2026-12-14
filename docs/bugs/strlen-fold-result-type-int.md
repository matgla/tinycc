# A folded `strlen("...")` has type `int`, not `size_t`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_funcall_opt_string_builtins`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the front end folds a string builtin on a constant string, the result is pushed with `vpushi`, i.e. as `int`.
For `strlen` the result must be `size_t`: `strlen("ab") - 3` is a huge unsigned value in C, but a negative `int` in
tcc, so comparisons and divisions on it go the other way.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f(void) { return strlen("ab") - 3 > 0; }
__attribute__((noinline)) int g(void) { return (strlen("abc") - 5) / 2 > 100; }
int main(void) { int a = f(); printf("%d\n", a); int b = g(); printf("%d\n", b); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1` / `1` |
| tcc -O0, -O1, -O2, -Os | `0` / `0` |

## Root cause
Pass: none (front end, every level).
source/frontend/gen/builtin/string.c:769 (`unary_funcall_opt_string_builtins`): `vpushi(folded_result)` gives the
folded value type `int` whatever the builtin's declared result type.
Missing condition: the folded value has the function's result type (`size_t` for strlen/strnlen, `int` for the
compare functions).

## Regression lock
none

## Likely fix
After `vpushi(folded_result)` set `vtop->type` to the call's return type (`result_type` / `*ret_type` already known
there), or push with `vpushs` for the size_t-returning builtins.

**Fix complexity:** S
