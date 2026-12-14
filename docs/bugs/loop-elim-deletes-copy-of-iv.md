# ssa:loop_unroll deletes `x = i` that stands right before `i = i + 1`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `try_eliminate_loop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`try_eliminate_loop` takes any ASSIGN from an IV that sits just before the IV's update for the copy-through temp. It does not
look at the destination. A user variable written there is deleted with the loop and keeps its old value. Plain C, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
static inline int id(int v){ return v; }
__attribute__((noinline)) int f(void){ int i=0,x=7; for(;i<100;){ x=id(i); i=i+1; } return x*1000+i; }
int main(void){ printf("%d\n",f()); return 0; }
```

| build | output |
|---|---|
| clang, gcc, tcc -O0, -O1 | `99100` |
| tcc -O2, -Os | **`7100`** |
| tcc -O2 with `-fno-loop-unroll` | `99100` |

The judge's IR execution check names `ssa:loop_unroll` (option-gated: `-fno-loop-unroll` makes -O2 right; `try_eliminate_loop` is called from source/opt/ssa/loop/loop_unroll.c:338). The loop as the pass gets it:

```
0004: V1 <-- V0 [ASSIGN]      x = i
0005: V0 <-- V0 ADD #1
```

Also wrong at -O2/-Os and right with `-fno-loop-unroll`: another IV as the source (`out/o.c`, `i=i+1; x=id(j); j=j+2;` gives
`7300`, expected `198300`), and `x` with its address taken (`out/v.c`, `int *px=&x;` ... `return *px*1000+i;` gives `7100`).

## Root cause

Pass: `ssa:loop_unroll` (no TCC_DISABLE_PASS name; `-fno-loop-unroll`).
`source/opt/flat/loop/loop_eliminate.c`, `try_eliminate_loop`, lines 321-337: the test is `i == def_idx - 1` and
`src1 == iv`. The ASSIGN's destination is never compared with the ADD's src1.

Missing condition: **a skipped ASSIGN writes the temporary that the IV's ADD reads, and nothing else reads that temporary**.

## Regression lock

none

## Likely fix

Skip the ASSIGN only if its destination is a TMP equal to src1 of `ivs[k].def_idx` and has no other use (in `x = i++` the
same temporary also feeds `x`; today the second ASSIGN blocks that).

**Fix complexity:** S
