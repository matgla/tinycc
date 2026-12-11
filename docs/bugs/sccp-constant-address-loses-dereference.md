# ssa:sccp turns `*a` into `a` when a phi of addresses becomes a constant: `if (x == 3) { if (x != 3) a = P + 1; } return *a;`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (verifying the card of `rewrite_loop_exit_phis_guarded`, the load variant of dead-loop-guarded-address-use) · **Reported by:** claude-opus-5-5

## Summary

When a phi turns out to be a constant, its uses are replaced by an immediate. A use as an address loses its dereference, and the
load gives the address. The constant must be an address written as a number, as for device registers. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
#define P ((unsigned *)0x20001000)   /* unused RAM of the board */
__attribute__((noinline)) unsigned f(int x)
{
  unsigned *a = P;
  if (x == 3) { if (x != 3) a = P + 1; }
  return *a;
}
int main(void)
{
  P[0] = 7;
  P[1] = 8;
  printf("%u\n", f(3));                /* 7 */
  return 0;
}
```

`7` at -O0; **`536875008`** (the address) at -O1, -O2 and -Os. The same with `if (c) a = P + ((x ^ x) & 3);`. Right for
`if (c) a = P;`: there the phi is folded while a copy `T0 <-- phi` still stands between it and the load. The phi has to become
constant after `ssa:cprop` has removed that copy. Not a program for the host (fixed addresses).

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. Right with `TCC_DISABLE_PASS=ssa:sccp`; `TCC_IR_EXEC=200`
names that pass.

## Root cause

`source/opt/ssa/scalar/sccp.c`, `sccp_set_instr_operands_imm` (1724): the new operand takes btype and is_unsigned of the use, not
`is_lval`. `sccp_materialize_const_phis` (1766) admits every instruction that has the phi in src1 or src2 and does not look at
`is_lval` either:

```
0007: T1 <-- T2***DEREF*** [LOAD]     before
0007: T1 <-- #536875008 [LOAD]        after
```

Missing condition: **the use reads the value of the phi, not the memory it points to**.

A store through the phi (`*a = x`) has the phi in `dest`, so the admission test refuses it; that case is right.

## Regression lock

None.

## Likely fix

In `sccp_materialize_const_phis`, refuse a use whose src1 or src2 is the phi with `is_lval`, as is done for the MLA accumulator.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: sccp_materialize_const_phis (opt/ssa/scalar/sccp.c:1766) must refuse a use whose operand carries is_lval.)
