# Storing one inline-asm output to a global overwrites the register that holds a later output

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (Sonnet review of `asm_gen_code`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary

The epilogue writes outputs back one by one. A store to a global needs a register for the address, and the
one picked (r3 here) still holds a later output that has not been stored yet.

## Reproducer

`out/a.c` (ARM asm, so the output is stated). Judge verdict: `o0`.

```c
// expect: 1 2 3 4 5 6
#include <stdio.h>
int g1, g2, g3, g4, g5, g6;
__attribute__((noinline)) void f(void)
{
  __asm__ volatile("movs %0,#1\n movs %1,#2\n movs %2,#3\n movs %3,#4\n movs %4,#5\n movs %5,#6"
                   : "=r"(g1), "=r"(g2), "=r"(g3), "=r"(g4), "=r"(g5), "=r"(g6));
}
int main(void)
{
  f();
  printf("%d %d %d %d %d %d\n", g1, g2, g3, g4, g5, g6);
  return 0;
}
```

| level | output |
| --- | --- |
| expected | `1 2 3 4 5 6` |
| tcc -O0, -O1, -O2, -Os | `1 2 3 -2147482840 5 6` |

-O0, -O1 and -O2 code of the write-back:

```
ldr r3, =g1 ; str r0, [r3]     <- r3 held output 3 (value 4)
ldr r3, =g2 ; str r1, [r3]
ldr r3, =g3 ; str r2, [r3]
ldr r2, =g4 ; str r3, [r2]     <- stores &g3
```

## Root cause

backend/arch/arm/thumb/arm-thumb-asm.c, `asm_gen_code`, epilogue, `case ST_HOME` (line 794):
`tcc_gen_mach_store_from_reg(stores[s].src, &stores[s].home)` takes a scratch register without knowing that
the `src` registers of the pending stores are live. The IR liveness does not contain the asm operand
registers. The parallel-move sequencing (lines 732-811) models a store's destination and source only, not its
scratch.

Missing condition: a scratch register taken during an output write-back must not be the source register of a
store that is still pending.

Not tried: a far stack home or an `ST_LLOCAL` store, which go through the same helpers.

## Regression lock

None.

## Likely fix

Exclude the `src` registers of all pending stores from scratch allocation while each store is emitted (the
backend's scratch exclusion mask).

**Fix complexity:** S
