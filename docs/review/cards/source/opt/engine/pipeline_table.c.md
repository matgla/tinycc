# source/opt/engine/pipeline_table.c

## `tcc_ir_opt_memory_trigger_ex`

- hash: 5cde6b7472
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  If opt_jump_threading is set, it removes fall-through jumps and compacts NOPs, then runs sl_forward and returns sl_forward's count.

**Needs.**
1. compact_nops runs after elim_fallthrough, so the NOPs do not stay in the IR.
2. The elim_fallthrough change is not counted, so the outer driver is told through ctx invalidation.
3. sl_forward sees the up-to-date block boundaries.

**Checked by.**
1. Line 153 calls compact_nops whenever elim_fallthrough returned non-zero.
2. CASCADE_END at line 155 invalidates the ctx if silent is set and total is 0. When total is non-zero the generation is bumped by the driver.
3. The order of lines 151-154.

**Tried.**  Two programs (out/a.c and out/b.c) were judged "same". 6 of 7 lines ran and line 153 did not.

**Open.**  Line 153 was not reached.

## `tcc_ir_opt_entry_store_cleanup_ex`

- hash: 96a9ba2e1f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Runs a fixed sequence of const_prop_tmp, const_var_prop, redundant_loop_check, dce, compact_nops, sl_forward, dead_var_store_elim, const_var_prop, dce and compact_nops once, and returns the count of reported changes.

**Needs.**
1. Each pass is sound on the IR the previous one left.
2. The dce and compact_nops changes are propagated through CASCADE_END.

**Checked by.**
1. The passes themselves. The order carries no condition of its own.
2. CASCADE_END at line 233.

**Tried.**  out/c.c (verification: constant entry-block stores to local arrays/struct fields read back later, entry_store made 3 changes) ran 15 of 15 lines: same.

**Open.**  The soundness of dead_var_store_elim and redundant_loop_check, which belong to other files.
