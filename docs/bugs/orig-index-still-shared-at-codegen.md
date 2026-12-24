# Instructions still share an orig_index when the orig_index-keyed side tables are filled

**Status:** open (partial fix 2026-12-24: gave `tcc_ir_fresh_orig_index(ir)` to four remaining zero/`slot` inserters in `licm.c` global-load and field-load hoist, `mem_inline.c:mi_emit_at`, and `stack_param_promote.c:create_assign_instr`; non-zero clone duplicates and `ir_check` remain open) · **Severity:** correctness (latent; no miscompile shown) · **Found:** 2026-12-11 (instrumentation while fixing the phi-copy and CSE-insert orig_index aliases) · **Reported by:** claude-opus-5-5

## Summary
`zero_half64`, `shift64_dead_half`, `bfi_params` and the barrel-shift table key their verdicts by
`orig_index`; two live instructions with the same index read each other's verdicts.  Two inserters that left
`orig_index` 0 were fixed together (`ra_emit_phi_copy` in ir/regalloc_phi.c, `gsym_cse_insert_before` in
opt/util/ir_insert.c: tests `bug_phi_copy_orig_index_alias`, `bug_cse_insert_orig_index_alias`).  After both,
a census at the start of `tcc_ir_opt_zero_half64` (non-NOP instructions whose `orig_index` an earlier one already
has) over `tests/ir_tests/[0-9]*.c bug_*.c` at -O2 still counts 179 duplicates in 1100+ files:

- 94 with `orig_index` 0, i.e. sharing the first instruction's entries: mostly ASSIGN, also LOAD, STORE, ADD and
  LOAD_INDEXED (e.g. `1001_licm_global_load_signedness.c`, functions `f`, `fc`, `f_same`: two LOADs at 3 and 4
  share index 0 with the ASSIGN at 0);
- 85 with a non-zero index: clones that kept the index of the instruction they copy (LICM keeps it on purpose,
  licm.c:2099/3038/3107; others not identified).  Most dups are in `bug_u64_constant_divmod.c`,
  `bug_comma_rhs_call_result.c`, `bug_u64_quotient_remainder_reuse.c`, `bug_switch_call_discarded_result.c`.

## Reproducer
Found by reading/instrumenting; no program shown to miscompile.  The census: in `tcc_ir_opt_zero_half64`, walk
the instructions with a `seen[max_orig_index + 1]` array and print each non-NOP whose `orig_index` is taken.

## Root cause
The inserters that build an `IRQuadCompact` zeroed (or copy one) and do not call `tcc_ir_fresh_orig_index`;
the remaining ones were not identified.  A shared index is harmless only while every side table gives both
instructions the same verdict, which nothing checks.

## Regression lock
none

## Likely fix
Find the remaining inserters (the census names the function and index; `-dump-ir-passes=all` the pass) and give
each inserted quad `tcc_ir_fresh_orig_index(ir)`; for deliberate clones (LICM) check that no side table is
filled before the clone and differs between the two.  An `ir_check` that no two non-NOP instructions share an
`orig_index` before the side tables are filled would keep it from coming back.

**Fix complexity:** M
