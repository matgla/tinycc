# IR dumps leave out the orig_index side tables, so two CMPs with different barrel shifts print the same

**Status:** open · **Severity:** tooling (blocks bug finding) · **Priority:** top · **Found:** 2026-12-06 (stage-3 report review of the local review pipeline) · **Reported by:** qwen3.8-flash-next (gap), checked and rewritten by claude-opus-5-5

## Summary
`barrel_shift_fusion` takes the shift out of a CMP/ADD/SUB operand and records it in `ir->barrel_shifts[orig_index]`
(source/opt/flat/fusion/barrel_shift.c:237); the other orig_index-keyed side tables (`zero_half64`,
`shift64_dead_half`, `bfi_params`, see source/backend/generators/function.c:1402-1406) work the same way. The IR dump
(`tcc_ir_dump`, source/ir/dump.c, used by `-dump-ir`, `-dump-ir-passes=` and `TCC_IR_EXEC_DUMP`) prints only the
operands, so after fusion `cmp i, n lsr #4` and `cmp i, n lsr #8` both print as `CMP P0,P1`. A reviewer reading the dump
cannot see the fact the instruction means, and a bug that loses or ignores the table
([redundant-cmp-ignores-barrel-shift](redundant-cmp-ignores-barrel-shift.md)) is invisible in every dump.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f2(unsigned a, unsigned n)
{
    if (a == (n >> 4)) return 1;
    if (a == (n >> 8)) return 2;
    return 3;
}
int main(void) { printf("%d %d\n", f2(4u, 64u), f2(0u, 256u)); return 0; }
```
`armv8m-tcc -O1 -dump-ir-passes=all -c t.c` prints, right before `ra:redundant_cmp`:
```
=== AFTER ra:fwd_diamond ===
0000: CMP P0,P1
0001: JMP to 3  if "=="
0002: RETURNVALUE #1
0003: CMP P0,P1
0004: T2 <-- #2 SELECT #3 [SELECT cond=0x95]
0005: RETURNVALUE T2
```
The two CMPs compare `P0` with `P1 >> 4` and with `P1 >> 8`; nothing in the dump says so. Wanted, e.g.:
```
0000: CMP P0,P1 lsr #4
0003: CMP P0,P1 lsr #8
```

## Root cause
source/ir/dump.c: `tcc_ir_dump` prints an instruction from its operands only and never reads the orig_index side tables
(`tcc_ir_barrel_shift_of` style lookup at source/ir/tccir_operand.c:1301 exists).

## Regression lock
None.

## Likely fix
In the instruction printer, after src2, print the barrel shift of the instruction when `ir->barrel_shifts` has one
(`lsl|lsr|asr|ror #n`, the encoding in tccir.h:1289), and likewise a short marker for `zero_half64`,
`shift64_dead_half` and `bfi_params`. Dump-only change, debug builds. Not verified.

**Fix complexity:** S
