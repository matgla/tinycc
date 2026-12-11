# global_sl_fwd forwards a store over a `case` label that the switch table jumps to

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary

A `case` label entered both by fall through and by the table is a join point. `global_sl_fwd` does not see it, and hands the value
stored on the fall-through path to the code after the label.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int g;
NI int c(int x, int y)
{
  g = x;
  switch (y)
  {
  case 0: g = 10; break;
  case 1: break;
  case 2: g = 12;
  case 3: return g + 1;
  case 4: g = 2; break;
  }
  return g;
}
int main(void) { printf("%d %d\n", c(5, 3), c(5, 2)); return 0; }
```

clang (with sanitizers) and tcc -O0 print `6 13`; tcc -O1, -O2 and -Os print `13 13`. With
`TCC_DISABLE_PASS=global_sl_fwd` -O2 prints `6 13`. `TCC_IR_EXEC=200`: `c: after global_sl_fwd: input 56: returns 0xd, was 0x36`.

IR after the pass (index 10 is in the table):

```
0004: VReg? <-- P1 SWITCH_TABLE #0
0009: GlobalSym(g)***DEREF*** <-- #12 [STORE]
0010: T1 <-- #12 ADD #1                       was: GlobalSym(g)***DEREF*** ADD #1
SWTAB 0: min=0 max=4 default=16 targets=[6,8,9,10,13]
```

## Root cause

`source/opt/flat/memory/sl_forward.c`, `tcc_ir_opt_global_sl_fwd__timed`: `actual_targets` (lines 4189-4199) is built from JUMP and
JUMPIF only, and `is_jump_target` is not set on this instruction when the pass first runs. The sibling
`tcc_ir_opt_sl_forward__timed` adds the SWITCH_TABLE targets and the default (from line 1074).

Missing condition: every instruction named by a switch table, default included, clears the tracked entries.

## Regression lock

None.

## Likely fix

Mark `table->targets[]` and `table->default_target` in `actual_targets`. Not verified (no compiler change or build made). Check
whether other passes rely on `is_jump_target` alone before the first `compact_nops`.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: actual_targets in tcc_ir_opt_global_sl_fwd__timed (opt/flat/memory/sl_forward.c:4189) must add the SWITCH_TABLE targets and default, as the sl_forward sibling already does.)
