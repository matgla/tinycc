# licm hoists a global's load out of a loop that an `asm goto` enters in the middle

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verification of the card of `tcc_ir_detect_loops`) · **Reported by:** claude-opus-5-5

## Summary

The load goes in front of the loop, the `asm goto` jumps past it, and the loop reads a register nobody wrote. Wrong code at -O1, -O2 and
-Os. The same missing case as in [ssa:bounds_iv](bounds-iv-ignores-asm-goto-entry.md).

## Reproducer

```c
#include <stdio.h>
#ifdef __arm__
#define J "b.w %l0"
#else
#define J "jmp %l0"
#endif
int G = 5;
__attribute__((noinline)) int f(int n, int k)
{
  int s = 0, i = 1;
  if (k) asm goto(J : : : : mid);
  i = 0;
  do { s += 2; mid: s += G; i++; } while (i < n);
  return s;
}
int main(void) { printf("%d %d\n", f(3, 0), f(3, 1)); return 0; }
```

`21 12` at -O0 and with gcc, **`21 4`** at -O1, -O2 and -Os (the 4 is what the register held). Right with
`TCC_DISABLE_PASS=licm_global_load`; not with `ssa:licm` or `licm_global_load_post` alone, since either one hoists.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`.

## Root cause

`source/opt/flat/loop/licm.c`, `tcc_ir_hoist_invariant_global_loads` (402): the scan for entries from outside (426-437) knows JUMP, JUMPIF,
SWITCH_TABLE and IJUMP, no INLINE_ASM. After `ssa:licm`:

```
0004: VReg? <-- #0                                  the asm goto, to 8
0005: V1 <-- #0 [ASSIGN]
0006: T2 <-- GlobalSym(1589)***DEREF*** [LOAD]
0007: V0 <-- V0 ADD #2
0008: V0 <-- V0 ADD T2
```

Missing condition: **no `asm goto` outside the loop names a label in it**.

`tcc_ir_hoist_invariant_field_ptr_loads` (1848-1866) has the same scan. There `fph_exec_check` asks the CFG, which has the asm edges, and the
field load of the same loop stayed where it was.

## Regression lock

None.

## Likely fix

`tcc_ir_asm_goto_target` in the scan, or no hoist when `ir->func_has_asm_goto`. One helper "is this range entered from outside" for this
function, its field pointer sibling and `biv_entered_from_outside` would keep the three alike.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The entry scan in tcc_ir_hoist_invariant_global_loads (licm.c) and its sibling tcc_ir_hoist_invariant_field_ptr_loads need the asm goto case (tcc_ir_asm_goto_target or func_has_asm_goto).)
