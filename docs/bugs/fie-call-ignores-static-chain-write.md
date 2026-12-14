# first_iter_exit keeps a local constant across a call to a nested function that writes it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `ld_step`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A call clears only locals whose address was taken by LEA. A nested function writes the parent local through the static chain, so the pass keeps `v == 0` and deletes the loop.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
#ifdef __TINYC__
NI int f(int n){ int v = 0; void s(void){ v = n; } s(); int c=0; while (v > 0) { c++; v--; } return c; }
#else
static NI void s(int *v, int n){ *v = n; }
NI int f(int n){ int v = 0; s(&v, n); int c=0; while (v > 0) { c++; v--; } return c; }
#endif
int main(void){ printf("%d\n", f(4)); return 0; }
```

File `out/c2.c` (the `#else` branch is the equivalent program for hosts without nested functions). Hosts and -O0: `4`. -O1, -O2, -Os: `0`. With TCC_DISABLE_PASS=ssa:first_iter_exit: correct output (verified at -O1/-O2).

## Root cause

source/opt/ssa/loop/first_iter_exit.c: `ld_step`, lines 131-144 with `ld_clear_all_addrtaken` (37-43): `var_addrtaken` is set by LEA only (line 166). Same condition as `licm-slot-read-ignores-static-chain.md`, in a different pass.

Missing condition: a call also clobbers every local captured by a nested function.

## Regression lock

none

## Likely fix

Seed `var_addrtaken` from the live intervals' addrtaken/captured flags (or clear every VAR at a call).

**Fix complexity:** S
