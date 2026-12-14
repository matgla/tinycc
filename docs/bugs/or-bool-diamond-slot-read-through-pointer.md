# or_bool_diamond deletes the slot's stores although the object is read through another pointer or a block copy

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review) · **Reported by:** MiniMax-M4

## Summary
`ssa_opt_or_bool_diamond` proves "the slot is referenced only by the diamond" by comparing the stack offset of the
instruction operands (`operand_references_slot`, source/opt/analysis/alias.c:77, compares `imm32` and the
local/llocal flags). A read of the same bytes through a pointer, through a call that receives the object's address, or
through a block copy of the object is not an operand at the slot's offset, so the two constant STOREs are deleted and
the later read sees whatever the frame held.

## Reproducer
`out/y1.c` (path: ~/.cache/tinycc-review/m4c/or_bool_diamond__ssa_opt_or_bool_diamond/out/y1.c), -O1/-O2/-Os:
```c
#include <stdio.h>
__attribute__((noinline)) int rd(int *p) { return p[1]; }
__attribute__((noinline)) void st(int *p, int v) { p[1] = v; }
__attribute__((noinline)) int f(int c)
{
  int fails = 0;
  int a[2];
  a[0] = 7;
  st(a, 0);
  if (c) a[1] = 1; else a[1] = 0;
  fails |= a[1];
  return fails + rd(a);
}
int main(void){ printf("%d\n", f(1)); printf("%d\n", f(0)); return 0; }
```
Hosts (clang with ASan+UBSan, clang -O2, gcc -O2) and tcc -O0: `2\n0\n`.
tcc -O1, -O2, -Os: `1\n0\n`.

Second shape, `out/y16.c`: the read is a `memcpy(&p, a, sizeof p)` of the array after the OR. Hosts and tcc -O0 print
`2\n0\n`; tcc -O1, -O2, -Os print uninitialised stack (`-2130706439\n268456992\n` in the judged run).

Pass: `ssa:or_bool_diamond` (the judge attributes the divergence to it: `"irexec": "ssa:or_bool_diamond"`).
The IR diff of the pass on `y1.c` is exactly the fold: `StackLoc[-8] <-- #1 [STORE]` becomes `V0 <-- V0 OR #1`,
`StackLoc[-8] <-- #0 [STORE]` becomes `V0 <-- V0 [ASSIGN]`, and the merge `V0 <-- V0 OR StackLoc[-8]` becomes `NOP`.

## Root cause
source/opt/ssa/cfg/or_bool_diamond.c: `ssa_opt_or_bool_diamond`, lines 147-166: the `extra_use` scan with
`ORBD_REFS_SLOT` (line 149) only sees an operand whose tag is STACKOFF, whose `imm32` equals the slot's and whose
vreg is negative.

**Missing condition:** the object that holds the slot must not be read through any other path — a pointer derived from
it, a call that receives its address, or a block copy of its bytes — before the pass deletes the two STOREs.

## Regression lock
none

## Likely fix
Reject when the frame object covering the slot may be read elsewhere: take the object's range with
`ir_opt_stack_slot_range_for_offset` (source/opt/analysis/alias.c) and reject if any instruction in the function takes a
stack address inside that range (`Addr[StackLoc[...]]`, a LEA of it), passes such an address to a call, or block-copies
or index-loads bytes of the range. The sibling report
[stack-bool-diamond-aliased-slot.md](stack-bool-diamond-aliased-slot.md) names the same fix for
`tcc_ir_opt_stack_bool_diamond`.

**Fix complexity:** M
