# ssa:deref_indexed reads the current index although the offset was computed before the loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `di_try`) · **Reported by:** claude-sonnet-5-5

## Summary

`off = i << 2` before a loop, `base + off` and its use inside, `i++` later in the body. The pass replaces `base + off` by
`base LOAD_INDEXED i, #2`. From the second trip on this reads at the new `i`, not at the one `off` was made from.

## Reproducer

```c
#include <stdio.h>
#define N __attribute__((noinline))
N int f(char *a, int i, int n) { int s = 0; int off = i << 2; do { int *q = (int *)(a + off); s = s * 10 + (n ^ *q); a += 4; i++; } while (--n); return s + i; }
int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
int main(void) { printf("%d\n", f((char *)a, 1, 3)); return 0; }
```

`119` with clang (-O0, UBSan and ASan silent) and tcc -O0; `171` at -O1, -O2 and -Os; `119` at -O2 with
`TCC_DISABLE_PASS=ssa:deref_indexed`. `TCC_IR_EXEC=200` blames `ssa:deref_indexed`. `x86_64-tcc -B.` prints `119` at -O0 and -O2 (IR not read).

## Root cause

```
0001: T8 <-- P1 SHL #2                 before the loop
0002: T11 <-- P0 LOAD_INDEXED P1       loop header (was T9 <-- P0 ADD T8)
0007: P0 <-- P0 ADD #4
0009: P1 <-- P1 ADD #1                 changes the index of the next trip
0013: JMP to 2
```

`source/opt/ssa/memory/deref_indexed.c`, `di_try` (163) asks `di_holds(ctx, idx, d, add_idx)`, which scans the instructions
numbered between the SHL and the ADD (`di_redefined`). `P1` is a parameter with several definitions; the one that matters is
after the ADD and reaches it by the back edge.

Missing condition: **no path from the SHL to the ADD redefines the index**.

## Regression lock

None.

## Likely fix

For an index that is not a single-definition temp, require the SHL in the ADD's block (then the linear range is every path),
or refuse.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: di_try in deref_indexed.c must refuse (or require the SHL in the ADD block) when the index has more than one definition.)
