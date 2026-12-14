# or_bool_diamond folds an OR that reads the slot wider than the two STOREs write it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review) · **Reported by:** MiniMax-M4

## Summary
`ssa_opt_or_bool_diamond` matches the false-arm STORE to the OR's slot operand with `stackoff_same_slot`
(source/opt/analysis/alias.c:70), which compares the offset and the local/llocal flags but not the operand's btype. A
byte store into a union and a 4-byte read of the same union therefore match, and the fold replaces
`acc |= u.i` (which ORs the whole word, including the bytes the diamond does not write) with `acc |= 1`.

## Reproducer
`out/y3.c` (path: ~/.cache/tinycc-review/m4c/or_bool_diamond__ssa_opt_or_bool_diamond/out/y3.c), -O1/-O2/-Os:
```c
#include <stdio.h>
union U { int i; unsigned char b[4]; };
__attribute__((noinline)) int f(int c)
{
  int fails = 0;
  union U u;
  u.b[1] = 1;
  u.b[2] = 0;
  u.b[3] = 0;
  if (c) u.b[0] = 1; else u.b[0] = 0;
  fails |= u.i;
  return fails;
}
int main(void){ printf("%d\n", f(1)); printf("%d\n", f(0)); return 0; }
```
Hosts (clang with ASan+UBSan, clang -O2, gcc -O2) and tcc -O0: `257\n256\n`.
tcc -O1, -O2, -Os: `1\n0\n`.

Pass: `ssa:or_bool_diamond` (the judge attributes the divergence to it: `"irexec": "ssa:or_bool_diamond"`).
The IR before the pass has `StackLoc[-8] <-- #1 [STORE]` (the byte store of `u.b[0]`) and
`V0 <-- V0 OR StackLoc[-8]` (the 4-byte read of `u.i`); after it, `V0 <-- V0 OR #1`, `V0 <-- V0 [ASSIGN]` and `NOP`.

## Root cause
source/opt/ssa/cfg/or_bool_diamond.c: `ssa_opt_or_bool_diamond`, lines 56 and 92 (`stackoff_same_slot`) and 179
(`irop_make_imm32(-1, 1, acc_btype)` builds the replacement immediate with the destination's btype, not the slot's).

**Missing condition:** the merge OR must read the slot with the same width the two STOREs write it.

## Regression lock
none

## Likely fix
Compare the btype of the OR's slot operand with the btype of the two STOREs' destination (their size through
`ir_opt_store_btype_size_bytes`, source/opt/analysis/alias.c) and `continue` when they differ.

**Fix complexity:** S
