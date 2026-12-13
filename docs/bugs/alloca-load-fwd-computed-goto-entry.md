# tcc_ir_opt_alloca_load_fwd folds a VLA base slot into a vreg although a label that only `goto *p` reaches sits between the SP_SAVE and the LOAD

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_alloca_load_fwd`) · **Reported by:** MiniMax-M4

## Summary

`alloca_load_fwd` turns `VLA_SP_SAVE slot; LOAD v <- slot` into `VLA_SP_SAVE v` and NOPs the LOAD, which moves the
definition of `v` from the LOAD to the SP_SAVE.  It refuses to do that when the LOAD is a jump target
(`dead_vla.c:490`), but `is_jump_target` is only set by JUMP/JUMPIF backpatching (`ir/gen/jump.c:44-46`), by switch
tables and by `asm goto` (`ir/gen/asm.c:81`, `tcc_ir_asm_mark_targets`).  A label whose address is taken and that
only `goto *p` reaches is never marked, so a computed goto into the middle of the pair is invisible to the pass.
The rewritten vreg is then not redefined at the label, and a path that jumps back there keeps whatever value the
vreg had before the jump.

## Reproducer

`out/p06_ijump_on_load.c` (also reproduced by `out/p07_nop_jump_target.c` for the NOP variant, see
`alloca-load-fwd-nop-jump-target.md`):

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n, int c)
{
  int x = 5;
  int *pa = 0;
  void *volatile tbl[2];
  int r = 0, k = 0;
  tbl[0] = &&lab;
  tbl[1] = &&out;
  int a[n];
  {
lab:
    pa = a;
    r += (pa == &x) ? 100 : 1;
    if (k == 0) {
      k = 1;
      pa = &x;
      goto *tbl[0];
    }
  }
out:
  return r;
}
int main(void)
{
  printf("%d\n", f(4, 0));
  return 0;
}
```

The label is inside a block that has no VLA of its own, so no `VLA_SP_RESTORE` is emitted at it
(`frontend/gen/stmt/block.c:1403` only restores when `cur_scope->vla.locorig` is set).

Output, `armv8m-tcc -fno-pic -mno-sb-relative-got`:

| level | output |
|---|---|
| -O0 | `2` (agrees with clang -O2, gcc -O2, clang with ASan+UBSan) |
| -O1 | `101` |
| -O2 | `101` |
| -Os | `101` |

With `TCC_DISABLE_PASS=alloca_load_fwd` every level prints `2`, so the fault is this pass.

IR around the pass (`-O2`, `-dump-ir-passes=all`):

```
=== AFTER dead_vla_struct ===          === AFTER alloca_load_fwd ===
0009: StackLoc[-20] <--                0009: V1 <--            <- SP_SAVE now defines V1
0010: V1 <-- StackLoc[-20] [LOAD]      0010: NOP               <- the label of `goto *tbl[0]`
...
0022: V1 <-- &V0                       0022: V1 <-- &V0
0023: IJMP StackLoc[-12]               0023: IJMP StackLoc[-12]
```

The computed goto's target is instruction 10.  Before the rewrite that instruction reloads `V1` from the slot, so
the second visit sees `a`; after the rewrite it is a NOP and `V1` still holds `&x` from instruction 22.

## Root cause

- pass: `alloca_load_fwd` (`source/opt/engine/pipeline_table.c:181`)
- function: `tcc_ir_opt_alloca_load_fwd`, `source/opt/flat/dce/dead_vla.c:462`
- line: `dead_vla.c:490` (`if (ld->is_jump_target) continue;`)

**Missing condition:** no control flow may enter between the SP_SAVE and the LOAD, and `ld->is_jump_target` does
not report a label that is only reached through `goto *p`.

## Regression lock

None.

## Likely fix

Either bail out of the whole pass for a function that contains a computed goto
(`ir_opt_fn_features(ir) & IR_FN_IJUMP`, as `tcc_ir_opt_dead_vla_struct_elim` does at `dead_vla.c:384`), or, precisely,
refuse the rewrite when any label noted with `tcc_ir_label_note` resolves to an instruction index in `(i, j]`.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `tcc_ir_opt_alloca_load_fwd` folds `VLA_SP_SAVE slot; LOAD v <- slot` into `VLA_SP_SAVE v` +
  NOP and refuses only when the LOAD (or a NOP in between) carries `is_jump_target`, but a label that only
  `goto *p` reaches is never marked, so a computed goto into the middle of the pair went unchecked and the
  folded vreg was undefined at that entry.
- Change: the precise variant of the Likely fix. For a function containing an IJUMP
  (`ir_opt_fn_features(ir) & IR_FN_IJUMP`), sync the recorded label indices once (`tcc_ir_label_sync`, the
  same `label_pos` data the CFG builder uses to place computed-goto block entries, `source/ir/cfg.c`) and skip
  the rewrite when any label resolves to an instruction index in `(i, j]`. Functions without an IJUMP keep the
  previous checks unchanged: every label they can reach is named by a JUMP/JUMPIF, a switch or an asm goto,
  which set `is_jump_target`. A first attempt that bailed out of the whole pass on any IJUMP (as
  `tcc_ir_opt_dead_vla_struct_elim` does) grew `main` of `tests/ir_tests/812_fuzz_hazard_profile_seed233.c`
  by +24 B at every level where the old binary was right, so the per-pair window check replaced it.
- Test: tests/ir_tests/1007_alloca_load_fwd_computed_goto_entry.c — the report's reproducer kept verbatim;
  fails on the unfixed compiler at -O1, -O2 and -Os (prints 101 instead of 2), passes at all four levels on
  the fixed one. A neighbour function without a computed goto checks the fold still fires where it is correct.
- Code size: finish.py totals -O1 7289802 -> 7289802 (+0), -O2 6214502 -> 6214502 (+0),
  -Os 6053738 -> 6053738 (+0); no function grew (finish.py: "no function grew").
- Not covered: this report cross-references `alloca-load-fwd-nop-jump-target.md` (the `p07_nop_jump_target.c`
  NOP variant), which was not in docs/bugs; it is now filed as
  docs/bugs/alloca-load-fwd-nop-jump-target.md (found by reading, reproducer not in the tree). The window
  check also blocks a label that resolves to a NOP inside the window, so the variant is likely covered, but
  the p07 program itself was not verified.
