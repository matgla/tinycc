# SSA: no phi in the entry block when it is a loop header

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.c-torture/compile/pr113759.c`.
Wrong code at -O1, -O2 and -Os, in very ordinary C.

## Reproducer

```c
#include <stdio.h>
short t[4] = {7, 8, 9, 10};
__attribute__((noinline)) int f(int c, int x, int y)
{
  int d;
  while (c >= 0) {
    d = t[c] * x;
    c--;
  }
  return d + y;
}
int main(void) { printf("%d\n", f(2, 3, 4)); return 0; }
```

25 at -O0 and in gcc, **8** at -O1 and -O2. `d` is assigned on every path this program takes.

## What happens

No instruction comes before the loop, so the loop header is block 0:

```
B0  preds: B1       CMP P0,#0 ; JMP to B2 if "<S"
B1  preds: B0       T3 <-- ... ; P0 <-- P0 ADD #-1 ; JMP to B0
B2  preds: B0       T1 <-- T2                       T2 has no definition
```

`cfg_fill_dom_frontiers` in `source/ir/cfg.c` (the loop with `if (bb->num_preds < 2) continue;`, line 663) skips a block
with one predecessor: it can be no join. Block 0 also has the edge from the caller, which the predecessor list does
not hold. So DF(B1) lacks B0, no phi is placed, and the loop's definition is dead.

## The condition that is missing

The entry block has an implicit predecessor. With one real predecessor it is already a join; and its dominance frontier
contains itself when a predecessor is dominated by it: the climb `while (runner != bb->idom)` must include block 0
(`idom(0) == 0` stops it one block early, so a definition in block 0 itself is missed too).

## Direction

For `b == 0` with `num_preds >= 1`: run the climb from each predecessor up to and including block 0. A phi then has
operands for the real predecessors only; on entry the variable has no value, which is what a phi without an operand for
an edge already means (`ra_resolve_phis` drops it). `IROptDU` users, `irverify` V5 and the interpreter must accept it;
`vrp.c` must not take the single-operand phi for "equal to its operand" when the variable can be read on the first
trip. The other way, often simpler: insert an empty entry block when block 0 has a predecessor, before dominators.
Then no pass needs the special case.

## A second shape: the value of the trip before

`gcc.c-torture/execute/pr68250.c` (found after register allocation). `i` is set on the first trip and read on the second;
27 at -O0 and in gcc, **17** at -O1, -O2 and -Os:

```c
#include <stdio.h>
int e = -1, g = 7, q = 2;
signed char k;
__attribute__((noinline)) void step(void) { k = e == -1 ? 5 : 0; }
__attribute__((noinline)) int f(void)
{
  signed char i;
  for (; e < 1; e++)
  {
    step();
    if (k)
      i = k; /* on the first trip; the second one reads it */
    if (i > q)
      g += 10;
  }
  return g;
}
int main(void) { printf("%d\n", f()); return 0; }
```

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: The entry block needs an implicit predecessor in cfg_df_walk (ir/cfg.c), plus agreement from phi users, irverify and vrp, or an empty entry block inserted before every pass that builds CFGs.)
