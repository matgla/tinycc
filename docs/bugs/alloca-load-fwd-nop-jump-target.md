# alloca_load_fwd NOP variant: a computed-goto label landing on a NOP between the SP_SAVE and the LOAD

**Status:** open · **Severity:** correctness (miscompile), unconfirmed · **Found:** 2026-12-03 (review of `tcc_ir_opt_alloca_load_fwd`) · **Reported by:** MiniMax-M4 (original review; this file was written up from the cross-reference in `alloca-load-fwd-computed-goto-entry.md`, found by reading — the reproducer is not in the tree)

## Summary

`alloca-load-fwd-computed-goto-entry.md` states that the same miscompile is also reproduced by
`out/p07_nop_jump_target.c`, "for the NOP variant", and points at this report, which was never filed.
The variant's shape is not shown there. Presumably: the label a computed goto (`goto *p`) reaches lands on a
NOP — e.g. one `dead_vla_struct_elim` or another pass left between the `VLA_SP_SAVE` and the `LOAD` — inside
the window `tcc_ir_opt_alloca_load_fwd` folds. After the fold the entry at that NOP skips the (rewritten)
SP_SAVE, so the vreg the computed goto's path reads is undefined/stale there, as in the main report.

## Reproducer

Not in the tree: the program `out/p07_nop_jump_target.c` exists only in the reviewer's review directory.
The main report's `out/p06_ijump_on_load.c` is frozen in
tests/ir_tests/1007_alloca_load_fwd_computed_goto_entry.c.

## Root cause

- pass: `alloca_load_fwd` (`source/opt/engine/pipeline_table.c:181`)
- function: `tcc_ir_opt_alloca_load_fwd`, `source/opt/flat/dce/dead_vla.c`
- missing condition: the same as in `alloca-load-fwd-computed-goto-entry.md` — `is_jump_target` is not set by
  computed-goto backpatching, so a label that only `goto *p` reaches is invisible to the pass.

## Regression lock

None.

## Likely fix

The fix of `alloca-load-fwd-computed-goto-entry.md` (ready to verify) skips the rewrite when any noted label
resolves to an index in `(i, j]` — that includes a label resolving to a NOP inside the window, since the
window spans the NOPs the scan skips. If that fix covers this variant, close this report without further
change; if the p07 shape turns out to differ (e.g. the NOP sits before the SP_SAVE, or another pass NOPs the
pair), apply the same window check there.