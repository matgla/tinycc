# ssa:loop_const_sim computes 0 for a loop that adds conditionally

**Status:** closed (already fixed on HEAD: reproducer folds to `movw r0, #925; bx lr` and prints `925` at -O0/-O1/-O2/-Os, verified 2026-12-24)

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/graphite/isl-ast-gen-if-2.c`. Wrong code, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(void)
{
  int i, res = 0;
  for (i = 0; i < 50; i++)
    if (i >= 25)
      res += i;
  return res;
}
int main(void) { printf("%d\n", f()); return 0; }
```

Expected `925`; prints **`0`**.

## What happens

```
0004: CMP V0,#25                      the rotated loop: body first, test at the end
0005: JMP to 7 if "<S"
0006: V1 <-- V1 ADD V0
0008: V0 <-- T0 ADD #1
0009: CMP V0,#50
0010: JMP to 4 if "<S"
becomes  V1 <-- #0 ; JMP to 6
```

## The condition that is missing

The simulation must execute the body in every trip and leave only by an edge out of the loop. It probably takes the first `JMP if "<S"` inside the body (the `if`) for the exit test. Condition: the exit test is the branch one of whose targets is outside the natural loop.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: The constant simulation in const_sim.c takes the first conditional jump inside the body for the exit; it needs to identify the exit test by its target lying outside the natural loop.)
