# source/opt/engine/pipeline_run.c

## `tcc_ir_opt_run_group`

- hash: 808436a50a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Runs the group's passes to a bounded fixpoint (optional trigger), skips a pass that was clean at the current generation, drops cached analyses after a reported change, compacts NOPs, and returns the sum of reported changes.

**Needs.**
1. A pass that mutates reports > 0 or invalidates the ctx itself; otherwise nothing cached under the old generation may be read as current.
2. A pass skipped as clean would have done nothing needed for correctness.
3. Analyses a pass `requires` are built for the current IR and the current `ctx->n`.
4. `ir->opt_generation` is non-zero only while the IR matches what the caches under that number describe.
5. A cache keyed on a generation number does not survive into another ctx, where numbering restarts at 1.
6. Compaction is followed by invalidation.
7. Stopping early (idle trigger, flag off, iteration limit, zero reported changes) leaves valid IR.
8. `last_clean_gen` is indexed only within bounds.

**Checked by.**
1. NOTHING in the driver. `pipeline_table.c: CASCADE_END` (line 41) covers cascades only when total == 0. False for `inline_param_copy` (partial rewrite with `left_behind` is not counted, `inline_param_copy.c` ~440-505) and for `const_local_table` (the `fold` path, ~774-783, rewrites without `changes++`). Both seen in dumps as an IR change with no `[OPT ...]` trace line.
2. 223 together with 1. After a silent mutation the skip, and the break at 253, only lose work: no table pass was found to be mandatory.
3. 228 and 237; but no entry in `pipeline_table.c` sets `requires` (PASS macros, lines 95-105), and the ctx gens of `known_bits` and `self_copy` are OPT_GEN_ENTRY_FLAT, so as far as read no group pass uses the cached DU.
4. 81-83 for ctx passes and nested ctxs. NOTHING for a plain pass that mutates and then asks `ir_opt_fn_features` or `ir_opt_frame_ptr` again.
5. `ctx.c: tcc_ir_opt_ctx_init` resets `fn_features_gen` only. NOTHING for `ir->frame_ptr`/`frame_ptr_gen`: one built at generation 1 in a ctx with no later change can be hit by the next ctx if the instruction count is equal (`ssa.c` and `regalloc_entry.c:2903` free it at some boundaries, not all).
6. 249-250.
7. 191, 193, 204, 253: each pass is a self-contained rewrite.
8. 177, 223, 238.

**Tried.**
- 1: `tests/ir_tests` (first 700 files) at -O2, IR dumps compared with the trace (`silent.py`): the two passes above; `kb_cascade` hits are probably the intended CASCADE_END silent path (not checked one by one).
- 1: out/a.c (inlined helper with mixed-width locals in a loop): same. Whether it took the partial-rewrite path was not checked.
- 1: out/c.c (const local table, struct copy, self memmove in a loop): same.
- 1, 5: out/b.c (escaped arrays, stores around calls): same. No evidence that it produced a stale frame_ptr hit.
- 7: out/d.c (repeated guards, struct copy, loop): same.

**Open.**
- Weak for 4 and 5: no program was shown to read a stale cache. The argument that stale data only over-approximates (the silent mutations mostly remove reads and instructions) is from reading, not tested.
- Cascades that invalidate inside and return 0 are then recorded clean at the new generation (241), so the comment at 239-240 is wrong for them. Only lost optimisation, by reading.
- The silent-mutation scan skips the first pass of each group in effect (boundary noise: `escape_copy_call`, `sl_forward`, `dse`, `uninit_ub`, `entry_store` hits were not examined) and ran at -O2 only.
- Lines 191-193 and 214-218 (flag off, pass disabled) were not run by the judge.

## `pipeline_trace_pass`

- hash: 0141de6dc2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Prints a per-pass change count to stderr when verbose>=2 and changes>0; no IR effect.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  v1.c (verifier, an -O1..-Os program with loops, 64-bit and string calls): ran, same; the print (21-22) needs -v -v.

**Open.**  nothing

## `pipeline_trace_group`

- hash: 844ff7c73a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Prints the group's convergence summary to stderr when verbose>=2; no IR effect.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  v1.c: ran, same; the print (29-30) needs -v -v.

**Open.**  nothing

## `pipeline_ensure_requirements`

- hash: d0cbd09b66
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the analyses (DU, merge bitmap, block starts, loops) a pass declares, rebuilding any whose generation is stale.

**Needs.**  1. Every requirement bit of the pass is honoured before it runs.
2. A pass that requires full DU gets full-mode DU (not TMP_ONLY).
3. Analyses are fresh for ctx->generation.

**Checked by.**  1. lines 37-46 test each bit (DU_TMP_ONLY only if DU not set, correct since FULL is a superset).
2. NOTHING: require_du passes ctx->du_mode (ctx.c:78), which is the mode last built (ctx.c:88). After any TMP_ONLY build via line 40, a later full-DU pass is given TMP_ONLY DU, at the same generation or after a rebuild, because du_mode stays TMP_ONLY.
3. ctx.c require_* compare *_gen with generation.

**Tried.**  2. Not reachable: no pass table entry uses IR_PASS_REQUIRES_DU_TMP_ONLY (grep over source/ finds only the define and line 39), so no program can set it; no program written. Latent. v1.c (verifier): the function ran but none of 38-46: no table entry sets any IR_PASS_REQUIRES_* bit (grep finds only the defines and these tests).

**Open.**  Latent defect for 2: it would need require_du to pass IR_DU_MODE_FULL; fix S. Becomes live as soon as a table entry sets REQUIRES_DU_TMP_ONLY before a full-DU pass.

## `pipeline_time_requirements`

- hash: 636e533f09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls pipeline_ensure_requirements, wrapped in a 'P:requirements' timer when pass timing is on.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  v1.c: ran without timing (58-60 unrun), same.

**Open.**  nothing

## `pipeline_apply_invalidations`

- hash: e99340e273
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops all cached analyses and bumps the generation after a pass reported changes.

**Needs.**  1. Called after every reported change, before any later pass or cache check uses the generation.

**Checked by.**  1. pipeline_run.c:206 (trigger), :237 (pass), compact_after at :250 and :273 invalidate directly; the call is unconditional, so no mask can be wrong.

**Tried.**  v1.c: 3 of 3 lines, same.

**Open.**  Cascade passes that mutate without reporting are bumped inside pipeline_table.c (CASCADE_END); not read.

## `pipeline_call`

- hash: 256fde185c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs one pass; for IR-taking passes it publishes ctx->generation in ir->opt_generation for the feature cache during the call and clears it after.

**Needs.**  1. opt_generation matches the IR state while the plain pass runs.
2. opt_generation is 0 after the call, so a stale cache is never served.
3. Ctx passes (cascades) do not get the cache.

**Checked by.**  1. ctx->generation is bumped at every reported change (pipeline_apply_invalidations).
2. line 83 clears it.
3. line 80 returns before line 81 for non-takes_ir passes.

**Tried.**  v1.c: 7 of 7 lines, same. A plain pass that mutates without returning changes>0 would leave the cache stale only within that pass; not tested.

**Open.**  A takes_ir pass that mutates and reports 0 leaves generation unchanged: pass-table contract, not checked per entry.

## `dbg_scan_overlap`

- hash: d36db7bdb5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Debug only (env SCAN_OVERLAP): prints the first pair of non-NOP instructions whose operand pool slot ranges overlap.

**Needs.**  1. Only reads the IR, and only when the flag is on.
2. Slot ranges match irop_config.

**Checked by.**  1. line 99 returns early; the loop has no writes.
2. na is computed from irop_config at 105/111.

**Tried.**  v1.c: only the early return ran (flag off), same.

**Open.**  nothing

## `dbg_scan_imm_dest`

- hash: b7d3914539
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Debug only (env SCAN_IMM_DEST): prints the first ASSIGN whose dest operand has an immediate tag.

**Needs.**  1. Read-only, flag-gated.

**Checked by.**  1. line 125 returns early; tcc_ir_op_get_dest bounds-checks the pool.

**Tried.**  v1.c: only the early return ran (flag off), same.

**Open.**  nothing

## `tcc_ir_opt_run_pipeline`

- hash: ff7f5c8b56
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs every pass group over the IR with one fresh context and returns the total change count.

**Needs.**  1. ctx is initialised before and freed after, so opt_generation and fn_features_gen are reset.
2. Analyses are invalidated after a group that compacts NOPs.
3. The group's own run handles its fixpoint.

**Checked by.**  1. lines 265, 276 (ctx_init/ctx_free reset both).
2. lines 272-273.
3. tcc_ir_opt_run_group (not in this group).

**Tried.**  v1.c: did not run.

**Open.**  Never run (verifier): dead code, no caller in source/ (only the declaration in opt_pipeline.h); the driver calls tcc_ir_opt_run_group directly.
