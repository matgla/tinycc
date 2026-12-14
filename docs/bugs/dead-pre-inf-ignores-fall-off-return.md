# dead_pre_inf replaces a whole function by `for (;;);`

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.c-torture/compile/pr52891-1.c` and `pr61222-1.c`.
Wrong code at -O2 and -Os. Severe: `while (1);` on an error path is common in firmware.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) void check(int **p)
{
  if (**p)
    while (1)
      ;
}
int main(void)
{
  int z = 0, *q = &z;
  check(&q);
  printf("returned\n");
  return 0;
}
```

Prints `returned` at -O0 and -O1. At -O2 `check` is one instruction, `b .`, and the program hangs.
Stores to non-volatile globals in such a function vanish with the rest.

## What happens

`tcc_ir_opt_dead_before_infinite_loop` (`source/opt/flat/dce/body_essential.c`) computes `can_reach[i]`: from `i`, can
control reach something observable? A `return` counts as observable (RETURNVOID / RETURNVALUE are anchors). But the
return of a void function has usually been elided: it is a jump to `n`, one past the last instruction, or falling off
the end:

```
TEST_ZERO T4
JMP to 13 if "=="     13 == n: the return
JMP to 12             the infinite loop
```

The fixpoint asks `t < n && can_reach[t]` and `i + 1 < n && can_reach[i + 1]`, so leaving the function counts as
reaching nothing.

## The condition that is missing

`can_reach[n]` is true: the exit is an anchor.

## Direction

Three tests: JUMP and JUMPIF with `t >= n`, and the fall-through with `i + 1 >= n` (also in the `default:` case), give
`reach = 1`. `ir_inf_dead_find_sink` then never meets such an edge, as its comment claims. Look for the same omission
in the other flat passes that walk successors by hand (`grep -n "t < n" source/opt/flat`).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: In tcc_ir_opt_dead_before_infinite_loop (body_essential.c) the four successor tests of the can_reach fixpoint must treat targets at or past n as reachable.)
