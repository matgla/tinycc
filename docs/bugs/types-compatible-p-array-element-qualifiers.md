# `__builtin_types_compatible_p(const int[3], int[3])` is 0

**Status:** open · **Severity:** correctness (wrong value) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC ignores the qualifiers of an array's element type here, as they are the array's own.

## Reproducer
`out/t1.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
int main(void){ printf("%d %d\n", __builtin_types_compatible_p(const int[3], int[3]), __builtin_types_compatible_p(volatile char[], char[])); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `1 1` |
| tcc -O0, -O1, -O2, -Os | `0 0` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 616-618 strip `const`/`volatile` from the outer type only; for an array they are on the element type.
Missing condition: top-level qualifiers of an array type (those of its innermost element) are ignored.

## Regression lock
none

## Likely fix
Strip the element qualifiers through array levels before comparing.

**Fix complexity:** S
