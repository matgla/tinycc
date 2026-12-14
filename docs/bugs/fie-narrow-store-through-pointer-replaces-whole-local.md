# first_iter_exit records a byte store through &V as the new value of the whole V

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `ld_step`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A one-byte store into an `int` makes the pass believe the int equals the stored byte, so it proves the loop exits on entry and deletes it.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI int f(int n){ int v = 0x100; unsigned char *p = (unsigned char*)&v; *p = 0; int c=0; while (v != 0) { c++; v >>= 1; if (c > n) break; } return c; }
int main(void){ printf("%d\n", f(100)); return 0; }
```

File `out/a.c`. Hosts and -O0: `9`. -O1, -O2, -Os: `0`. Culprit: `ssa:first_iter_exit` (judge irexec; with TCC_DISABLE_PASS the difference is gone).

## Root cause

source/opt/ssa/loop/first_iter_exit.c: `ld_step`, lines 237-243 (store through a known `&V`); lines 219-227 (direct stack store) have the same missing test by reading, not by a program.

Missing condition: a store updates `var_state[V]` with the stored value only if it covers all of V at offset 0; otherwise V must become unknown.

## Regression lock

none

## Likely fix

Compare the access width (dest btype) and offset with V's size; on a partial or unknown-width store set V unknown. `ld_resolve` should apply the same test to loads.

**Fix complexity:** S
