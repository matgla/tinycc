# source/opt/engine/pipeline_table.c

## `tcc_ir_opt_known_bits_cascade_ex`

- hash: 95ae7f40ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Runs known_bits, const_prop_tmp, the branch generators, dce, elim_fallthrough, compact_nops, sl_forward and global_sl_fwd up to 8 times until a round reports no change, and returns the summed counts.

**Needs.**
1. Each pass is sound when run on the IR the previous one left. Block boundaries, jump targets and the cached analyses have to be fresh each round.
2. dce and compact_nops changes are reported as silent, so the outer driver's cache is invalidated when nothing else changed.
3. The local branch ctx (bctx) neither leaks nor leaves stale caches in ir.
4. The passes honour their own option flags (opt_store_load_fwd, opt_jump_threading), since the slot is gated only by opt_const_prop.

**Checked by.**
1. Each pass's own checks. This function adds no condition of its own. Compact_nops renumbers the jump targets, and every later pass reads the IR afresh.
2. CASCADE_END at line 74 invalidates the ctx only if silent is set and total is 0. If total is non-zero the outer driver bumps the generation itself.
3. tcc_ir_opt_ctx_free at line 62 frees the caches. ctx_init and ctx_free reset ir->fn_features_gen and ir->opt_generation.
4. NOTHING. Lines 65, 67 and 69 call eliminate_fallthrough, sl_forward and global_sl_fwd with no flag test. memory_trigger_ex tests opt_jump_threading and the table entry tests opt_store_load_fwd.

**Tried.**  Item 4: this is an option-honouring gap and not a miscompile, so no program was written for it. Two programs (out/a.c, out/b.c, with guards that collapse after known_bits and with stores forwarded across them) were judged "same". They only reached memory_trigger_ex, so they prove nothing about this function. out/c.c (verification: a runtime-indexed store keeps entry_store off a slot so the memory group's sl_forward fires, then a masked/shifted guard) ran 18 of 19 lines (not 72): same.

**Open.**  The soundness of the individual passes belongs to their own files. Whether a -fno-store-load-fwd or -fno-jump-threading build is meant to turn off lines 65-69 inside this cascade was not checked. Line 72 (a ninth round) not reached.

## `tcc_ir_opt_const_prop_cascade_ex`

- hash: 9bd9d562c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs const_prop_tmp, const_var_prop and value_tracking up to 4 times until a round reports no change, then runs const_prop_tmp once more, and returns the summed counts.

**Needs.**
1. Each pass is sound on its own.
2. The counts mean "changed"; a zero return means the IR is unchanged.

**Checked by.**
1. The passes themselves. This function has no condition of its own.
2. The sums of the pass returns at lines 83-85 and 90. No silent mutation happens here, because none of the passes called is dce or compact_nops, so CASCADE_END is not needed.

**Tried.**  out/c.c (verification) ran 13 of 13 lines through the memory group (sl_forward fired, const_cascade made 7 changes at -O1): same.

**Open.**  Whether const_prop_tmp changes that are not reported would leave the outer driver's cache stale. This was not checked.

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
