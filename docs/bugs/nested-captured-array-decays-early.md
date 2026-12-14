# A captured array in a nested function is already a pointer: `sizeof(a)` is 4, `&a` is refused

**Status:** open · **Severity:** correctness (miscompile, rejects-valid) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Inside a GNU nested function `sizeof(a)` of the parent's `int a[8]` gives 4 and the element count 1. `&a` gives `error: lvalue expected` at every level (`out/n1.c`; gcc prints `32 8 3 / 32 3`).

## Reproducer
`out/n2.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
__attribute__((noinline)) void outer(int i){ int a[8] = {1,2,3,4,5,6,7,8}; void in(void){ printf("%d %d %d\n", (int)sizeof(a), (int)(sizeof(a)/sizeof(a[0])), a[i]); } in(); }
int main(void){ outer(2); return 0; }
// expect: 32 8 3
```

| | output |
|---|---|
| gcc -O2 (run by hand) = stated output | `32 8 3` |
| tcc -O0, -O1 | `4 1 3` |
| tcc -O2, -Os | `32 8 3` (the nested body is not parsed through the capture there: inference, presumably inlined) |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 2196-2199 take the address and clear `VT_ARRAY` at the primary expression, before `sizeof` or `&` see it. Not the VLA case of `nested-sizeof-parent-vla-garbage.md`.
Missing condition: an array designator stays an array until a context that decays it.

## Regression lock
none

## Likely fix
Give the captured array the representation a local array has (no `VT_LVAL`) instead of decaying here.

**Fix complexity:** S
