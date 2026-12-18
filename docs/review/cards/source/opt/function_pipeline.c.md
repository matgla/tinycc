# source/opt/function_pipeline.c

## `run_dead_store_and_cleanup`

- hash: f3395fac41
- status: draft
- report: func-write-summary-ignores-asm-read.md, func-write-summary-misses-reads-and-rewrites.md, dead-init-via-call-ignores-indexed-read.md, dead-init-via-call-ignores-asm-goto-exit.md, gdcse-computed-goto-label.md, bitfield-unit-narrow-misses-store-indexed-base.md, bitfield-unit-narrow-takes-deref-for-word.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Runs phase 4 on the IR in place: call-result generators, dead_init_via_call, the late_cleanup group (repeated
with the generators up to 4 times), memmove_to_indexed_stores, compact_nops, global_deref_cse and bitfield_unit_narrow.

**Needs.**
1. Each analysis context is fresh for the IR it reads; no def-use or block data outlives a rewrite by another pass.
2. A store removed before a call is not read before the callee overwrites it, on any path, by any kind of read.
3. The callee's write summary claims only bytes it writes on every path before any read of them.
4. A removed sret call's buffer is not observable afterwards, including through an address that escaped before the call.
5. A call result folded into `*V`: V holds the same address at the call, and nothing between the call and the old store
   reads or writes `*V`, branches or is a jump target.
6. A call turned into CALLVOID has no reader of its result.
7. A global read shared by global_deref_cse is not written between the reads, and its definition reaches every use.
8. Jump targets stay right after compact_nops, and compaction precedes passes that need adjacency.
9. memmove_to_indexed_stores and bitfield_unit_narrow keep memory and every use of the values they remove.

**Checked by.**
1. Lines 182/185, 195/197, 203/205, 209/211 (a new context for each run, freed after it).
2. `dead_init_via_call.c: tcc_ir_opt_dead_init_via_call` checks jumps, calls and lvalue stack operands only; indexed
   reads and asm goto are open reports. Other pointer reads and inline asm in the caller: NOTHING.
3. `func_write_summary.c: tcc_ir_compute_func_write_summary`; inline asm read: NOTHING (new report); pointer and index
   reads: open report.
4. `call_result.c: dead_sret_call` follows the address only into a vreg destination. An address stored to a global or
   passed to a call before the sret call: NOTHING.
5. `call_result.c: fold_call_result_store` tests only that V has some definition before the call. Redefinition of V,
   access to `*V` or control flow in between: NOTHING.
6. `call_result.c: dead_call_result` (def-use count; forward scan for temp-local destinations). Not attacked.
7. `global_deref_cse.c: gdcse_clobbers`, the is_jump_target flush and `gdcse_apply`; computed-goto label: open report.
   A memory-destination write by an op other than STORE: NOTHING.
8. `compact_nops.c: tcc_ir_opt_compact_nops` (not read); lines 219 and 230.
9. Not reviewed here; open reports exist for bitfield_unit_narrow.

**Tried.**
- 2: not attacked beyond the open reports.
- 3: asm read in the callee: hit (`out/fws1.c`). Struct copy of `*p` before the writes (`out/fws2.c`): same.
- 4: `out/sret1.c` to `sret4.c`: same. The sret result went into a hidden temporary and was copied out by memmove, so
  the user's object was never the sret buffer. The condition was probably not exercised.
- 5: `out/fold1.c`, `fold2.c`: same. No `CALL --> StackLoc` seen in the fold2 dump or the fold1 IR read, so the generator
  probably never fired. Weak.
- 7: `out/gd1.c` (store through pointer, atomic add, conditional first read): same.

**Open.**  memmove_to_indexed_stores (822 lines), bitfield_unit_narrow, compact_nops and the passes in late_cleanup_group
were not reviewed. Lines 209-211 (second round of the cleanup loop) and 230 never ran in any program, so the repeat
loop is untested. Conditions 4 and 5 are unproven either way.

## `run_opt_pipeline`

- hash: 32ead59b0b
- status: draft
- report: call-chain-rename-ignores-address-taken-var.md, call-chain-rename-ignores-asm-goto-exit.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Runs the fusion generators, add_deref_fold, call_chain_rename, stackoff_addr_cse, the LEA folds and the bool generators in a fixed order over one shared IROptCtx, then compacts NOPs.

**Needs.**
1. Each pass runs only at the optimisation level or flag that enables it.
2. A pass that uses ctx caches (DU, n) does not see them stale after an earlier pass rewrote the IR.
3. Passes that insert instructions keep jump targets right, and later passes read the new instruction count.
4. The ir->opt_generation caches (fn features, frame pointer map) are not served stale to the direct run_ir calls.
5. NOPs are compacted, with targets renumbered, before the next phase.
6. call_chain_rename: the renamed variable is not observable except through the rewritten operands.
7. add_deref_fold: nothing between the ADD and the use writes the loaded memory or enters the range.

**Checked by.**
1. Lines 81, 84, 87, 90, 93, 99, 102, 105, 108, 111.
2. Partly: lines 94 and 112 invalidate. Lines 82, 85 and 88 share one DU with no invalidation between them: NOTHING.
3. Passes read ir->next_instruction_index themselves; line 112 refreshes ctx->n. Target fixup is in gsym_cse_insert_before (not read).
4. `engine/ctx.c: tcc_ir_opt_ctx_init` sets opt_generation = 0 (line 36), so the caches are not served.
5. Line 116 (compact_nops body not read).
6. NOTHING for address-taken (new report) and for asm goto (known report).
7. add_deref_fold.c tests only STORE*, CALL*, JUMP, JUMPIF: NOTHING for inline asm, block copy, non-STORE memory writes, labels.

**Tried.**
2. NOTHING-case not attacked directly; sac.c and the others ran all 30 lines, same.
6. ccr_addr.c, ccr_nested.c: hit. ccr_mla.c, ccr_mla2.c (no MLA formed in the dumped one), ccr_asm.c, ccr_lval.c: same.
7. adf_asm.c: same (base add went to a VAR, so no fold). adf_label.c: same. Attacked, not guarded.
3. sac.c (frame-array bases in a loop): same; whether the CSE inserted anything was not checked.
- bool.c (idempotent && and ||, volatile): same; whether BOOL_AND/OR was formed was not checked.

**Open.**  Weak on everything but call_chain_rename: the callee passes (fusion gens, lea_fold, lea_rmw_fold, pair_reorder, compact_nops) were not reviewed, and "30 lines ran" says only that the driver ran, not that a rewrite fired. Condition 2 for lines 82-88 depends on whether the generators tolerate a stale DU (not read).

## `run_post_pipeline_passes`

- hash: 33054a72ac
- status: draft
- report: pack64-tautology-ignores-store-through-address.md, pack64-zext-source-read-at-or.md, pack64-stores-ignore-computed-goto-label.md, stack-addr-cse-ignores-control-flow.md, setif-neg-join-target.md, select-ignores-label-address.md, and64-narrow-shrinks-volatile-64bit-load.md, asm-input-int64-register-value-loses-high-word.md, inline-asm-arm-q-r-h-operand-modifiers-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Runs the last IR rewrite passes (memmove folding, 64-bit pair folds and narrowing, sdiv by a power of two, stack-address CSE, compare folding, jump cleanup, forwarding, assign fusion, if-conversion) in a fixed order, gated by option and optimisation level.

**Needs.**
1. Each pass preserves meaning on the IR its predecessors leave.
2. After a pass NOPs instructions and compaction is needed, jump targets are renumbered before the next pass.
3. A pass that moves a read of an operand to a later instruction proves nothing wrote it in between (through its address, a call or asm too).
4. A pass that relies on flags (select, setif_neg_to_select) runs after every pass that could drop or move the flag setter.
5. Passes left on at -O0 (pack64_implicit, select) are right on unoptimised IR (volatile, multiple definitions).
6. cmp_narrow_64 sees every definition of a compared value, asm outputs included.
7. and64_narrow and shift64_extract_ubfx run before shift64_dead_half (regalloc).
8. sdiv_pow2 runs after the constant folders.

**Checked by.**
1. NOTHING here; each callee's own tests. Open reports above show it failing.
2. function_pipeline.c:274 (memmove only; the other callees were not checked for leaving targets on NOPs).
3. NOTHING here; pack64_tautology and pack64 fail it (reported).
4. Order only: function_pipeline.c:355-359, nothing but dbg/dump calls follows in this function; setif-neg-join-target.md shows the order is not enough.
5. NOTHING here (279-280, 354-355 are only the disable knob).
6. NOTHING: cmp_narrow_64.c's var_def_idx fallback counts only STORE (and LEA as unsure).
7. function_pipeline.c:335-341 and the caller order (function_pipeline.c: this runs before register allocation).
8. function_pipeline.c:290, after the phases at 446-448.

**Tried.** (all "same" unless said; attacked, not guarded)
- tautology: x changed through pointer or call between the halves, or after the pack: hit (a.c, g.c), the known report.
- tautology: lo from (uint16_t)x, (unsigned char)v, or the word at &x+4 (b.c).
- cmp_narrow_64: two-definition ternary temps, VAR redefined by +=, if, loop (c.c, d.c, i.c).
- cmp_narrow_64 with asm output (j.c, m.c): o0, the known asm 64-bit operand bug (asm-input-int64-register-value-loses-high-word.md, output side), so condition 6 was not exercised.
- cmp_narrow_64 with an asm output written through `%Q0`/`%R0` (n.c): error, tcc refuses the Arm modifiers (inline-asm-arm-q-r-h-operand-modifiers-rejected.md).
- pack64_implicit: signed int / char low half, short high half, high source changed between SHL and OR through a variable (e.c, f.c).
- shl32 chains, sdiv by 2/8/16 and 64-bit division, 64-bit shift/mask extracts (k.c, o.c).
- select: volatile arm, guarded deref arm, computed arm, asm goto, switch; negated SETIF (h.c, l.c, o.c).
- memcpy/memmove from a local array or struct, with a conditional store (p.c); lines 273-274 never ran.

**Open.**
- Weak on memmove_to_indexed_stores: it never rewrote anything (273-274 not run).
- The callees' bodies were read only in part (pack64, pack64_tautology, cmp_narrow_64, assign_fuse, stack_addr_cse, part of if_convert); not shl32_or_chain, sdiv_pow2, and64_narrow, ubfx, cmp_stack_addr_fold, var_tmp_fwd, eliminate_fallthrough, memmove.
- pack64_implicit moves the read of the SHL's source down to the OR (pack64.c, tcc_ir_opt_pack64_implicit), although pack64-zext-source-read-at-or.md says it moves none. No valid program found that breaks it.
- Condition 6 by reading only: an asm output is not a definition the fallback sees.
- The comment at 265-269 (latent -O0 64-bit bitfield bug masked by pack64_implicit) was not investigated.

## `run_propagation_passes`

- hash: dcf972e13d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Runs const_call_replace (opt_ipc), the propagation group, symaddr_cse (-O1+) and compact_nops on one function; returns nothing.

**Needs.**
1. Each pass runs only when its own soundness conditions hold (this function adds no condition).
2. A pass that changes the instruction count leaves the IROptCtx fresh (a new ctx is made per group).
3. compact_nops runs after symaddr_cse so jump targets are renumbered.

**Checked by.**
1. NOTHING here: gating is only opt_ipc / optimize>=1; no nested-frame or setjmp guard; each pass is expected to guard itself.
2. function_pipeline.c:56-58 (ctx_init/ctx_free around the group).
3. function_pipeline.c:69.

**Tried.**  1: n1.c and n2.c (a GNU nested function writing a captured struct local) went through this function at all 15 lines: judged same. The open report const-call-replace-drops-volatile-argument-read.md belongs to a callee.

**Open.**  Whether const_call_replace needs the nested-frame guard that Phase 3 uses was not tested beyond n1/n2 (they have no call to a constant function).

## `run_store_load_fwd_passes`

- hash: 9397c26077
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the store-to-load forwarding passes and the memory group, each under opt_store_load_fwd and not-shared-with-nested, except struct_copy_roundtrip_elim, which is gated by opt_redundant_store only.

**Needs.**
1. A frame shared with nested functions or a static chain is invisible to escape analysis, so no forwarding pass may run on it.
2. struct_copy_roundtrip_elim is sound for the function whenever it runs.

**Checked by.**
1. function_pipeline.c:249 (`tcc_ir_frame_shared_with_nested`).
2. NOTHING at the call site: it relies on the pass (`copy_source_load_fwd` at line 251; `cmp_expr_fold` follow-up was retired with `cmp_expr_fold.c`). The open reports struct-copy-roundtrip-ignores-inline-asm-write.md and struct-copy-roundtrip-ignores-computed-goto-label.md cover the pass itself.

**Tried.**  2: n1.c: `B = A; g(); A = B;` with a nested g that writes A: same (the pass keeps it). n2.c: copy from a global then a nested write and read: same. Line 134 never ran in these.

**Open.**  Whether the roundtrip pass bails out on a nested-function frame by itself is not proved; a pass-internal look at struct_copy_roundtrip_elim.c was not done.

## `analyze_function_properties`

- hash: ff7625aec9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets *out to 1 when a non-static function with parameters calls a function whose name contains memcpy or memmove and touches a non-local symbol.

**Needs.**
1. none beyond the types (the result is a heuristic hint for the caller).

**Checked by.**
1. none beyond the types.

**Tried.**  n1.c and n2.c ran all lines but 385: no difference.

**Open.**  A name-substring match (`my_memcpy_wrapper`) over-approximates, an aggregate copy lowered to something else under-approximates; what the consumer in function.c does with a wrong answer was not read.

## `tcc_ir_opt_run_function_pipeline`

- hash: 2592c86fb1
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from Sonnet 5.5)
- kind: fact

**Says.**  Runs the pipeline in order: tail recursion, switch_head, `run_early_ssa_stage`, `run_propagation_passes`, opt pipeline, store/load forwarding, dead store and cleanup, post-pipeline, property analysis, and late reopt/memmove passes; returns nothing.

**Needs.**
1. Pass order: tail_recursion and switch_head before anything moves the layout they recorded.
2. `run_early_ssa_stage` runs on acyclic functions at `-O1+` before `run_propagation_passes` so flat scalar/memory/fusion passes see promoted SSA temps and pruned early CFG.
3. memmove_global_load_fwd is sound on a frame shared with nested functions.

**Checked by.**
1. `function_pipeline.c:707-715`.
2. `function_pipeline.c:716-722`.
3. NOTHING (line 453 tests optimize and opt_redundant_store only); the open report memmove-global-fwd-ignores-call-result.md covers the pass.

**Tried.**  3: n1.c and n2.c, which have nested functions, reached 17 of 23 lines: same.

**Open.**  Late reopt phase (ir_late_reopt_phase) paths were not exercised.

## `run_early_ssa_stage`

- hash: e1a92ed189
- status: draft
- report: none
- by: Antigravity, 2026-12-18
- kind: rewrites

**Says.**  At `-O1+` (including cyclic functions), builds SSA, runs the early target-independent SSA passes (`tcc_ir_opt_run_ssa_early`), deconstructs out of SSA (`tcc_ir_ssa_deconstruct`), frees SSA/CFG, and when `opt_jump_threading` is enabled runs a convergence loop (`jump_threading`, `eliminate_fallthrough`, `jumpif_invert`, optional `orphan_cmp_elim` + `dce`, `compact_nops`) followed by `canon_loop_header_branches` (including relocating split header exit trampolines past the loop body before `final_exit`).

**Needs.**
1. Skipped when `-O0` or disabled via `TCC_DISABLE_PASS=ssa:early`.
2. `tcc_ir_ssa_deconstruct` promotes multi-def TEMPs and coalesces single-block/disjoint copies before subsequent stages run, and `canon_loop_header_branches` restores canonical loop header branch/trampoline layout.

**Checked by.**
1. `function_pipeline.c`: checks `optimize < 1` and `tcc_ir_opt_pass_disabled("ssa:early")`.
2. `function_pipeline.c`: calls `tcc_ir_opt_run_ssa_early`, `tcc_ir_ssa_deconstruct`, frees SSA/CFG, and runs jump-threading/cleanup + `canon_loop_header_branches`.

**Tried.**  Verified across `test_codegen_asm.py` (`307 passed`), `test_qemu.py` (`6957 passed, 1 skipped, 4 xfailed`), `test_golden_ir.py` (`23 passed`), `test-frontend` (`233 passed`), `test-asm` (`201 passed`), `diff_olevels.py --seeds 0-2000` (`0` divergences), and `regression_disasm.py --suite ir` (`-283` / `-0.55%` instructions).

**Open.**  Nothing.
