# ssa:branch folds `&p1 == &p2` to true

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/fold-addr-1.c, tree-ssa/ssa-ccp-3.c, analyzer/data-model-1.c`. Wrong code, -O1 up.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(char p1, char p2) { return &p1 == &p2; }
int main(void) { printf("%d\n", f(1, 2)); return 0; }
```

Expected `0`; prints **`1`**.

## What happens

```
T0 <-- &P0
T1 <-- &P1
CMP T0,T1 ; T2 <-- (cond "==")        replaced by #1
```

## The condition that is missing

Two addresses are equal only when object **and** offset are equal. A PARAM without a home yet has no stack offset; its LEA is probably resolved to offset 0 for both. Compare the vregs, and answer "unknown" when the home is not laid out.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: the address-equality fold in ssa_opt_branch (opt/ssa, driver.c "ssa:branch") only needs to answer unknown when the LEA operands are PARAMs without a stack home.)
