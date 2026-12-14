# or_bool_diamond folds a diamond that a label only `goto *p` or `asm goto` enters

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review) · **Reported by:** MiniMax-M4

## Summary
`ssa_opt_or_bool_diamond` enumerates the edges into the merge OR and into the false-arm STORE by scanning
JUMP/JUMPIF operands and the switch tables. It never looks at `ir->label_pos` (the labels whose address is taken), at
`tcc_ir_asm_goto_target` or at `is_jump_target`, and it never looks for any entry into the JUMP in front of the merge
OR. A label that only `goto *p` or `asm goto` reaches therefore enters the diamond where the pass assumes only its own
edges: entering the JUMP skips the true-arm store, so the original ORs the slot's old value while the folded code ORs 1;
entering the merge OR re-ORs the slot, which the fold has turned into a NOP.

## Reproducer
`out/y8.c` (path: ~/.cache/tinycc-review/m4c/or_bool_diamond__ssa_opt_or_bool_diamond/out/y8.c), -O1/-O2/-Os:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int c, int sel)
{
  void *tab[2];
  int fails = 0;
  int again = 0;
  int a[2];
  a[0] = 7;
  tab[0] = &&L0;
  tab[1] = &&L1;
  if (c) a[1] = 1; else a[1] = 0;
  goto M;
L1:
  goto M;
M:
  fails |= a[1];
  if (sel == 1 && !again) { again = 1; fails = 0; goto *tab[1]; }
L0:
  return fails + a[0];
}
int main(void){ printf("%d\n", f(1, 1)); printf("%d\n", f(0, 0)); return 0; }
```
Hosts (clang with ASan+UBSan, clang -O2, gcc -O2) and tcc -O0: `8\n7\n`.
tcc -O1, -O2, -Os: `7\n7\n`.

Two more shapes, same output `8\n7\n` against `7\n7\n` at -O1/-O2/-Os:
`out/y2.c` puts the label on the merge OR itself (`L1: fails |= a[1];`), `out/y5b.c` reaches the JUMP with an
`asm goto` instead of a computed goto.

Pass: `ssa:or_bool_diamond`. The judge could not name a pass for these three (`"irexec": null`); the IR diff of the
pass is the fold itself — `StackLoc[-20] <-- #1 [STORE]` becomes `V0 <-- V0 OR #1`, `StackLoc[-20] <-- #0 [STORE]`
becomes `V0 <-- V0 [ASSIGN]` and the merge `V0 <-- V0 OR StackLoc[-20]` becomes `NOP` — and the wrong value is the
one that fold predicts.

## Root cause
source/opt/ssa/cfg/or_bool_diamond.c: `ssa_opt_or_bool_diamond`, lines 62-86 (the unique-JUMP scan) and 119-145 (the
`extra_target` scan over JUMP/JUMPIF and the switch tables). Neither loop looks at the JUMP at `i_jmp`, and neither
looks at the edges the IR does not spell out.

**Missing condition:** the JUMP in front of the merge OR and the merge OR itself must be entered only through the edges
the pass enumerates — no label reached only by `goto *p` or `asm goto` may sit on `i_jmp`, on `i_or` or on
`i_st_f`.

## Regression lock
none

## Likely fix
Reject the function when `ir->func_has_label_addr` or `ir->func_has_asm_goto` is set, or scan
`ir->label_pos[IR_LABEL_WORDS * k + 1]` and `tcc_ir_asm_goto_target(ir, q, k)` for `i_jmp`, `i_or` and `i_st_f`
and require `!is_jump_target` on `i_jmp`. A plain `goto`, a switch and a back edge into `i_jmp` need no new test:
`ssa:cfg_cleanup` threads them into jumps to `i_or`, which lines 62-86 already reject (`out/y18.c`, `out/y19.c`,
`out/y20.c` do not fire).

**Fix complexity:** S
