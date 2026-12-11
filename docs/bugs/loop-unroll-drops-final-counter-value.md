# ssa:loop_unroll drops the counter's final value when an outer loop reads it

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/pr54669.c, torture/pr100934.c`. Wrong code, -O2.

## Reproducer

```c
#include <stdio.h>
int a[10] = {9};
__attribute__((noinline)) void f(void)
{
  int i;
  for (i = 0; i < 1;) {
    int b[3];
    for (i = 0; i < 1; i++)
      b[i] = a[i];
    a[0] = b[0];
  }
}
int main(void) { f(); printf("%d\n", a[0]); return 0; }
```

Expected `9`; **never ends**.

## What happens

```
0002: CMP V1,#1                       the outer test reads V1
...   the inner loop, unrolled once; V1 <-- 1 is gone
0023: JMP to 2
```

## The condition that is missing

After complete unrolling the counter needs its exit value (`init + trips * step`) unless it is dead at the exit. Dead is a property of all paths from the exit, the back edge of an enclosing loop included: here the only reader comes **before** the loop in the instruction order.

## The same in `try_eliminate_loop_symbolic`

Found 2026-12-02 (card of that function, claude-opus-5-5). Wrong at -O2; -Os is right, it does not take inner loops.

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n, int m)
{
  int i = 0, s = 0, t = 0;
  while (m--) { t += i; s = 0; for (i = 0; i < n; i++) s += 3; t ^= s; }
  return t;
}
int main(void) { printf("%d\n", f(5, 4)); return 0; }
```

Expected `59`, prints **`0`**. `loop_eliminate.c:105` looks for readers from the exit to the end of the function only; `t += i` stands
before the loop. `try_eliminate_loop` (370) has the same scan.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: the liveness scan after the exit (loop_eliminate.c ~105 and ~370, and the full-unroll counter handling in opt/ssa/loop/loop_unroll.c) must consider readers on back edges of enclosing loops, i.e. a CFG-based deadness test instead of a linear scan.)
