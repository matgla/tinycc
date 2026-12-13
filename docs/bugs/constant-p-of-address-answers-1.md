# `__builtin_constant_p` answers 1 for an array, a function and a volatile element

**Status:** open · **Severity:** correctness (wrong value) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
gcc and clang answer 0 for each. 1 lets a program pick the constant-only branch for a value that is not a compile-time constant.

## Reproducer
`out/p1.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
int g; int ga[4];
const volatile int cv[2] = {1, 2};
void fn(void){}
int main(void){ printf("%d %d %d %d\n", __builtin_constant_p(&g), __builtin_constant_p(ga), __builtin_constant_p(fn), __builtin_constant_p(cv[1])); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `0 0 0 0` |
| tcc -O0, -O1, -O2, -Os | `0 1 1 1` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): line 657 accepts any `VT_CONST` symbol address unless `addrtaken` is set (so `&g` gives 0 only because `&` marks it); lines 662-679 accept a `volatile` object in a read-only section.
Missing condition: the operand is a value known at compile time: no symbol address (string literals excepted), nothing volatile.

## Regression lock
none

## Likely fix
Refuse `VT_SYM` except string literals, and refuse `VT_VOLATILE`.

**Fix complexity:** S
