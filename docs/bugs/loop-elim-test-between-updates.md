# ssa:loop_unroll: a loop that exits from the middle of its body is replaced with wrong final values

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `try_eliminate_loop`) · **Reported by:** claude-sonnet-5-5

## Summary

`try_eliminate_loop` gives every IV the value `init + trip_count * step`. That holds only when the exit test comes before all
updates or after all of them. With an update on each side, one IV is wrong by one step. Wrong code at -O2 and -Os, plain C.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI int f(void){ int s=0,i=0; for(;;){ s+=3; if(i>=100) break; i++; } return s; }
NI int g(void){ int i=0,s=0; for(;;){ i++; if(i>=100) break; s+=3; } return s*1000+i; }
int main(void){ printf("%d %d\n",f(),g()); return 0; }
```

`303 297100` in clang (`-fsanitize=undefined,address`, silent), -O0 and -O1; **`300 300100`** at -O2 and -Os. Right with
`TCC_DISABLE_PASS=ssa:loop_unroll`; `TCC_IR_EXEC=200` names that pass.

`f` after the pass: `0002: V0 <-- #300 [ASSIGN]`.

## Root cause

`source/opt/flat/loop/loop_eliminate.c`, `try_eliminate_loop`: line 290 computes one `trip_count`, line 367 applies it to every IV.
Nothing compares `cmp_idx` with `ivs[k].def_idx`.

Missing condition: **every IV update of the body is on the same side of the exit test**.

## Regression lock

None.

## Likely fix

Refuse unless all `def_idx` are before `cmp_idx` or all after it, and check which count each of the two shapes needs. The same
fix as [loop-elim-symbolic-test-between-updates](loop-elim-symbolic-test-between-updates.md).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: try_eliminate_loop must refuse unless every ivs[k].def_idx lies on the same side of cmp_idx, a few lines in opt/flat/loop/loop_eliminate.c.)
