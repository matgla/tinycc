# `__builtin_expect` returns its argument unconverted instead of a `long`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__builtin_expect(0.5, 0)` must be `(long)0.5 == 0`; tcc keeps the double, so the condition is true. `sizeof` is that of the argument (`out/be2.c`: 8 for a `long long`, 1 for a `signed char`; hosts 4).

## Reproducer
`out/be.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
__attribute__((noinline)) void ex(double d){ printf("%d\n", __builtin_expect(d, 0) ? 1 : 0); }
int main(void){ ex(0.5); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `0` |
| tcc -O0, -O1, -O2, -Os | `1` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 552-556: `parse_builtin_params(0, "ee"); vpop();` with no conversion (the result also stays an lvalue: `__builtin_expect(x, 0) = 3;` compiles, gcc refuses it).
Missing condition: both arguments and the result have type `long`.

## Regression lock
none

## Likely fix
`gen_assign_cast` to `long` on the first argument (and load it).

**Fix complexity:** S
