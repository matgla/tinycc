# source/opt/flat/loop/loop_detect.c

## `tcc_ir_detect_loops`

- hash: e26d85bbad
- status: draft
- report: sccp-loop-cap-hides-slot-write.md, sccp-computed-goto-back-edge.md, redundant-loop-check-guard-does-not-dominate.md, bounds-iv-ignores-asm-goto-entry.md, licm-global-load-ignores-asm-goto-entry.md
- by: Strata (Qwen3.8-Flash-Next), 2026-12-02
- kind: fact

**Says.** A JUMP or JUMPIF aimed at an earlier instruction closes a loop: the target is that loop's first
instruction, the jump is its last, everything between them in the linear order runs once per trip, and the nearest
non-jump instruction before the target runs once before each entry into it.

**Needs.**

1. The backward jump really returns to a point it can reach again, so that [target, jump] is a loop and not a
   stretch of straight-line code with a jump landing in it.
2. The body of that loop lies in [target, jump]: nothing that runs on a trip is outside it, nothing that does not
   run on a trip is inside it. A body with two latches is two ranges.
3. `end_idx` and `body_instrs` describe the same loop.
4. `preheader_idx` sits in the block that falls through into the header, and every path that reaches the loop
   passes through it.
5. `target` is an instruction index of this function; a back edge to the jump itself is still a loop.
6. `depth` counts the reported loops that contain this one.
7. The detection itself moves nothing and evaluates nothing.
8. The reported indices stay true while the caller edits the IR (the ramp and every body window are sized once, at
   detection).
9. Every cycle of the function is covered by a reported loop: a caller may take "in no loop" as a proof.
10. The range [start, end] is entered only at `start`, and its first instructions dominate the rest: a caller may take a test near the header as a
    fact about the body.

**Checked by.**

1. NOTHING here: line 20 ("Pattern-based ... not general control flow") and line 204 ("No reachability check; a
   distance cap stands in for a path back to the header") say so. Re-derived per caller: `licm.c: licm_run`
   (2486-2512) builds natural loops from the CFG and dominators and hoists from those, not from these ranges;
   `licm.c: tcc_ir_hoist_invariant_global_loads` (426-437) and `tcc_ir_hoist_invariant_field_ptr_loads` (1848-1859)
   refuse any loop a jump outside the range points into (an `asm goto` is not seen, see 10); `loop_exit_analysis.c: collect_body_instructions` (267-272)
   refuses a body with an internal JUMPIF; `dead_loop.c: dead_loop_body_hi` (100-201, natural loop from the
   CFG) and `loop_has_mid_body_exit` (1347). `redundant_loop_check.c` does not re-derive it: 40-46 look at redefinitions only and 100 at the
   guard's target, see 10. Not re-checked in `regalloc.c` (289-307) or `stack_param_promote.c` (76-83, 221):
   both only weight register pressure, so a wrong answer costs speed or code size, not correctness.
2. NOTHING: the filter (226-256) keeps only the widest range per header and the extension (193-218) is a distance
   guess. Known false in real code, and worked around in the consumer: `sccp.c: sccp_loop_clobbers_slot` (782-810) —
   a multi-arm body "can be recorded as SEVERAL overlapping linear ranges ... the clobbering store sat in a sibling
   range of the SAME natural loop (fuzz seed longlong:5039)" — fixed there by unioning the overlapping ranges, not
   here. `bounds_iv.c` (19-29) instead states the one-entry shape it needs and verifies it.
3. NOTHING: 213-218 enlarges `body_instrs` / `num_body_instrs` and leaves `end_idx` at the back edge. Clamped by
   `licm.c` (312, 453, 1277, 1876, 1996); read unclamped by `regalloc.c` (297-305) and by `tcc_ir_is_in_loop`
   (331-342) through `stack_param_promote.c:221`; widened on purpose by `iv_strength_reduction.c` (306-319).
4. NOTHING: 173-183 only walks back past JUMP/JUMPIF, it does not stop at a block boundary. Required by the
   consumers that insert there: `licm.c:417` demands `preheader_idx == header_idx - 1` (and 420-425 that it is not
   inside another loop, 426-437 that nothing enters the range from outside); `licm.c:2521-2547` demands a unique
   out-of-loop predecessor that dominates the header. `iv_strength_reduction.c` (1249, 335-337) inserts at
   `preheader_idx + 1` after only a `>= 0` test and a CMP→JUMPIF adjacency test (343-348); nothing tests that an
   entry path passes that point. The behaviour is pinned as intended by `tests/unit/arm/armv8m/test_opt_licm.c`
   (740-788): "preheader_idx = nearest non-jump instruction walking back from header".
5. 143-144 (with the comment on why `target >= 0` is needed); empty IR and no-back-edge are pinned by
   `test_opt_licm.c` (790-828). A back edge to itself is not reported at all — probe C below.
6. 259-275, over the reported ranges, so it inherits 1-3. Consumers are heuristics only: `loop_unroll.c:257`,
   `regalloc.c:300`, `ssa/loop/loop_rotate.c:39`.
7. n/a: the function reads the instruction array and allocates; it moves no instruction and touches no value.
8. Not here: `ctx.c: tcc_ir_opt_ctx_require_loops` (115-124) with `pipeline_run.c: pipeline_apply_invalidations`
   (63-72) and `pipeline_table.c:44` for pipeline passes; `tcc_ir_loops_shift_bodies` (302-329) used by
   `licm.c: glh_shift_after` (390-400) and `loop_unroll.c:399`; `licm.c: licm_run` re-detects after its own
   insertions (2449-2456).
9. NOTHING: 138 looks at JUMP and JUMPIF only (no IJUMP, SWITCH_TABLE, `asm goto`), 146-150 stops at `LICM_MAX_LOOPS` without
   telling the caller. `sccp.c: sccp_loop_clobbers_slot` and `sccp_loop_writes_slot_between` need it; only `asm goto` is
   handled there (`sccp_has_asm_goto_back_edge`). See the reports. A missed loop costs licm only a rewrite.
10. NOTHING here: a jump into the range does not change the report. By caller:
    - `redundant_loop_check.c`: NOTHING. The guard may be behind another test, may be jumped past, and may come after the compare. Report.
    - `bounds_iv.c: biv_entered_from_outside` (243) and `licm.c: tcc_ir_hoist_invariant_global_loads` (426-437): every jump except
      `asm goto`. Two reports.
    - `licm.c: tcc_ir_hoist_invariant_field_ptr_loads`: the same scan, but `fph_exec_check` (1671) asks the CFG, which has the asm edges.
    - `dead_loop.c`: the CFG (`dead_loop_body_hi`; `dl_collect_body` for rotated loops, which `dl_single_latch` relies on; not attacked here).
    - `regalloc.c`, `stack_param_promote.c`, `entry_store_prop.c`: weights and budgets only.

Correction to 3, 4, 6 and 8: `flat/loop/iv_strength_reduction.c`, `flat/loop/loop_unroll.c` and `ssa/loop/loop_rotate.c` do not
get their loops from here (the SSA drivers build them from the CFG), and no pass sets `IR_PASS_REQUIRES_LOOPS`, so `ctx->loops`
is unused. The walk of 4 can also stop on a RETURN, IJUMP or SWITCH_TABLE.

**Tried.**

- Condition 1, 2, 3, 4, 5 on hand-built IR run against the detector (four shapes, `/tmp/tinycc-review/probe.c`,
  linked against `build/source/opt/flat/loop/loop_detect.o`):
  - A — header 3, latch 4, and index 2 (header-1) is a `JUMP -> 4`: reported `header=3 start=3 end=4
    preheader=1`. The claimed fall-through predecessor is two instructions above a block terminator, and nothing
    falls through into 3 at all.
  - B — header 1, latch 3, and index 2 is a `JUMP -> 5` (past the latch): reported `end=3` with
    `num_body_instrs=5`, body `1 2 3 4 5` — the return at 4 and the block at 5, which only index 2 reaches, are
    inside the body and outside `end_idx`.
  - C — `JUMP -> itself`: `num_loops=0`, the loop is not reported.
  - D — the shape `tcc.c` produces for a `goto` into a loop body: two loops, `header=6 end=11` with body extended
    to 22 (the exit block), and `header=9 end=21` whose whole range sits inside the first loop's body; both
    `depth=1`, and the second one's preheader (6) is inside the first loop.
- Conditions 1-4 through the real compiler: `/tmp/tinycc-review/t0.c`, `t2.c`, `t3.c` (a `goto` into a `for` body,
  a `goto` to the use inside a `for` body, an uninitialised-`i` variant), each run at `-O0 -O1 -O2 -Os` on QEMU
  and against `gcc -O0`: every level printed the same value, so no report. `-dump-ir-passes=all` on `t2.c` shows the
  two ranges of D (`JMP to 9` at 21 entering the range `[6,11]`, which is what makes `licm.c:426-437` decline it)
  and on `t3.c` shows the reported header is the IV increment (9) with `preheader=6`, i.e. the `goto` path
  (`JMP to 12` at 4) skips any insert at 7.
- 10: a non-local `goto` from a nested function into a `do` loop (constant limit, global load, field load): right at all levels, because the landing is a JUMPIF
  at the function's entry, which every scan sees.
- 10: `asm goto` into a `for` loop: right, `loop_rotate.c:88` refuses functions with `asm goto`, so the unrotated loop does not match. The `do` loop does.
- 9, in `redundant_loop_check.c`: the pass takes "no JUMP back edge carries the new value here" as a proof; with `goto *p` that is wrong (program E of the report).
- `redundant_loop_check.c` runs only when `entry_store` changed something. The first twelve programs never reached it and were right for that reason alone.
- 10, in `redundant_loop_check.c`: a `switch` into the body and code between the loop's end and its exit target, entered from outside: wrong, programs F, G and H of the report.
- 9, in `redundant_loop_check.c`: a SWITCH_TABLE behind the case bodies, the counter changed in a case that goes back to the switch: right, the JUMP to the head of the switch is a back
  edge the scan sees.
- 1, 2, 10, in `dead_loop.c`: no wrong code from the detector's ranges. Two latches, jumps and a `switch` into the body, nested and consecutive loops, a conditional call in the
  body: right; `dead_loop_body_hi` and `dl_collect_body` build the loop from the CFG. `goto *p`, `asm goto` and `setjmp` never get there: `ssa.c:156` (`ssa_has_unsupported_ops`).

**Open.** `entry_store_prop.c:1795` uses the loops for a register budget only; `const_sim.c`, `vectorize.c`, `loop_guard_elim` and
`backedge_phi_hoist` do not call the detector. Not run: an `asm goto` as the back edge that carries a new
counter to the compare in `redundant_loop_check.c` (need 9). A SWITCH_TABLE can have its targets before itself (the dispatch at 39, case 0 at 9, when
`goto again` leads to the switch and `switch_head` leaves it alone); `ssa:sccp` was not attacked with that shape. Not looked at: whether a `while (1);`
lowers to the self-back-edge of probe C; every insertion done while an `IRLoops` is alive (only licm and loop_unroll confirmed).

- verified: Claude Opus 5.5, 2026-12-03: need 10 was missing; under 1 `redundant_loop_check.c` was listed as re-deriving the loop shape and does not (five wrong
  programs); the entry scans of bounds_iv and the global load hoist miss `asm goto`; the open question on IJUMP in `redundant_loop_check.c` is a bug.
- verified: Claude Opus 5.5, 2026-12-03 (second round): the open points on SWITCH_TABLE, the code before the exit target, and `dead_loop.c` are closed.

## `tcc_ir_free_loops`

- hash: 4b2dd79d11
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Frees the loop array, the ramp and the `IRLoops` of a result of `tcc_ir_detect_loops`; NULL is allowed.

**Needs.**  (1) every pointer it frees was allocated with the allocator `tcc_free` undoes. (2) Nothing else still points into `loops` or `loops->ramp`.

**Checked by.**  1: loop_detect.c: `tcc_ir_detect_loops` (tcc_mallocz at 122, tcc_realloc at 150, tcc_malloc at 161); the NULL return at 120 is accepted by line 293. 2: `ctx.c: tcc_ir_opt_ctx_reset` sets `ctx->loops = NULL` after; `stack_param_promote.c: tcc_ir_promote_loop_stack_params` frees at 173/234 and uses nothing afterwards.

**Tried.**  Nothing to try.

**Open.**  nothing.

## `tcc_ir_loops_shift_bodies`

- hash: 45651eac41
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  After `delta` instructions were inserted (or removed) at `pos`, adds `delta` to every body entry `>= pos` of the loops `first..num_loops-1` except `skip`; entries that nested loops share through the ramp move once.

**Needs.**
1. Every non-NULL `body_instrs` is a window of `ramp` that ends inside `ramp_len`, or lies outside the ramp entirely (then it must be privately owned).
2. `pos` and `delta` are exactly those of the insertion the caller just made with `tcc_ir_insert_instruction_before` (jump targets moved by the same rule, line 368).
3. The loops below `first` and the `skip`ped loop are never read again with their body entries, or are fixed by the caller itself.
4. A shared entry gets `delta` once, whatever the order of the loops and whatever `first` cuts (the owner of the shared entry may lie below `first`).
5. `first` in `[-1, num_loops]`, `delta != 0` (else the caller wanted a shift that did not happen), no integer overflow of `pos + delta`.

**Checked by.**
1. loop_detect.c: `tcc_ir_detect_loops` lines 188-195 (window `ramp + target`, length `max_idx - target + 1`), 236-237 (NULL for a dropped loop), 162 (`ramp_len` = instruction count); lines 314 and 320 here only guard, they do not make it true.
2. licm.c: `glh_shift_after` 399 (its own header/start/end/preheader loop uses the same `>= pos`), loop_unroll.c: 425 (`orig_end + 1`, `extra`); line 304 only drops `delta == 0`.
3. licm.c: `glh_shift_after` is called with `li` after loop `li` was finished (`tcc_ir_hoist_invariant_global_loads` 538, `glh_shift_after` callers 2026 and 2116). loop_unroll.c: the skipped loop keeps a body that ends at `orig_end`, below the insertion point, so it needs no shift. NOTHING for the other `insert_instr_at` / NOP-out sites in licm.c that run while a `IRLoops` is alive (e.g. `fph_emit_guard` 1816-1818, covered only if `ng + k` at 2116 counts them).
4. Lines 306 and 317-323 (`done` marks ramp offsets, not loops). NOTHING for a ramp entry shared with a loop whose window starts below `first` and that was shifted by its caller by hand: the caller of 2 must not do that (`glh_shift_after` never shifts the body of the loop it just processed).
5. NOTHING: callers only (licm.c 538, 2026, 2116; loop_unroll.c 425).

**Tried.**  (3) p8_field.c: three nested loops over struct fields plus a trailing loop, 17 of 20 lines ran incl. the `done[k]` branch, same. p9_seq.c: three sequential loops each with an inner one, 17 of 20 lines, same. p3_three.c: three nested loops with globals, 17 of 20, same. (4) p6_three2.c, p7_spp2.c: same. (5) p2_nest.c: same.

**Open.**  The call at loop_unroll.c:425 cannot shift anything: the growth branch it sits in is taken only when `loops->num_loops == 1` (line 389) and then the only loop is the skipped one; it is dead code that would only matter if the single-loop restriction is lifted. Whether `fph_emit_guard`'s two insertions are always counted in the `ng + k` of licm.c:2116 was not checked. Lines 305 (delta 0) and 313 (NULL body inside the range) never ran.

## `tcc_ir_is_in_loop`

- hash: 1ce27aa1e9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when `instr_idx` is one of the loop's body entries, else 0 (NULL loop: 0).

**Needs.**  (1) `body_instrs[0..num_body_instrs)` are current instruction indices. (2) An answer "no" for an instruction that is in the loop only costs the caller a smaller `span_end` (a budget), never correctness.

**Checked by.**  1: stack_param_promote.c: `tcc_ir_promote_loop_stack_params` detects at 171, reads at 221 and frees at 234 before its first insertion at 273. 2: stack_param_promote.c:220-227: the result only sets `used_in_loop` and raises `span_end` to `end_idx`; a too-small `span_end` can let a promotion through that `call_budget` would have refused, which is register pressure for the allocator, not a wrong value.

**Tried.**  p1_spp.c, p5_head0.c, p7_spp2.c (stack params used in a `for`, a `do` and a nested loop, each with a call): same, 6-7 of 7 lines ran.

**Open.**  Line 334 cannot run from the only caller (it passes `&loops->loops[L]`).

## `tcc_ir_insert_instruction_before`

- hash: aca891bae2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Puts one copy of `*new_q` at `before_idx`, moves the instruction and every jump target, switch-table target, label position and frame scope at or after it up by one; returns `before_idx`.

**Needs.**
1. `0 <= before_idx <= next_instruction_index`; the pool slots of `new_q` are already allocated in `ir->iroperand_pool`.
2. The array grows to hold the instruction (`compact_instructions_size` starts above 0, the doubling at 349 reaches the needed size).
3. Jump and switch targets move by the same rule as the instruction (target `>= before_idx` gets `+1`), and nothing else in the IR numbers instructions.
4. `new_q` is not a JUMP/JUMPIF: the loop at 361-374 also visits the inserted slot and would move its own target.
5. `new_q` is fully initialised: `orig_index` must not hand the copy another instruction's side-table annotations (barrel_shifts, zero_half64, shift64_dead_half, bfi_params) or its label address, `is_jump_target` 0.
6. Every holder of instruction indices (an `IRLoops`, `ctx->block_starts`) is told; this function only knows the IR's own tables.

**Checked by.**
1. NOTHING beyond the callers: licm.c 536 (`insert_at + c`), stack_param_promote.c:273 (0), mem_inline.c:209 (`slot`), sl_forward.c:982, sret_nrvo.c:393, exit_sink.c:244, frame_dfe.c:1108-1143; the pool is filled right before each call (licm.c 534-536, stack_param_promote.c:115-116).
2. ir/gen/state.c:128 (`QUADRUPLE_INIT_SIZE`), ir/pool.c:103; `tcc_hot_realloc` result checked at 351. The one-step doubling runs in a `while`, so one insertion that needs more than twice the size is still covered.
3. Lines 364-374, 377-390, `frame.c: tcc_ir_frame_scope_insert` (labels, frame objects, exec scopes). NOTHING for `lt_errrets` / `lt_selrets` (instruction indices kept for `-Wlifetime`), which no insertion moves; they are read before the optimiser in the runs made.
4. NOTHING: the ops the callers insert are LOAD (licm.c:532, 2085), MUL (3102), ASSIGN (stack_param_promote.c:108, sl_forward.c `yfp_assign`), STORE (frame_dfe.c:1108-1143), mem_inline's copies, and exit_sink.c:244 copies `*q` of whatever op it sinks.
5. sret_nrvo.c:392, frame_dfe.c:1089, sl_forward.c:710 give a fresh `orig_index`; licm.c:2098/3034/3103 copy the original's. NOTHING for licm.c:531 (`IRQuadCompact ld = {0}`: `orig_index` 0, the first instruction's) and stack_param_promote.c:107 (`q = {0}`), and mem_inline.c:197 reuses the call's own `slot` as `orig_index`.
6. licm.c: `glh_shift_after` 399 and 2116 for the loops it still uses; stack_param_promote.c:234 frees them first; `ctx.c: tcc_ir_opt_ctx_invalidate` drops `block_starts` on the next generation.

**Tried.**  (4) No program: no caller inserts a branch; exit_sink's `moved` was read, its source is a non-branch instruction in the paths seen. (5) p2_nest.c, p3_three.c, p6_three2.c, p8_field.c, p9_seq.c (hoisted global and field loads, several per loop, nested and sequential): same. p1_spp.c, p5_head0.c, p7_spp2.c (entry copy at index 0 in front of a loop whose header follows param setup): same. (3) p4_exit.c (`continue`, `break`, two loops, forward jumps out of a body): same.

**Open.**  The `orig_index` 0 of the licm global-load copy and of the stack-param entry copy was not shown harmless or harmful: it matters only if instruction with `orig_index` 0 carries an annotation for LOAD/ASSIGN, which the side tables do not seem to record for those ops. exit_sink.c:244 inserting a copy of an instruction whose op is JUMP/JUMPIF would get its target bumped by one: not seen, not excluded. `lt_errrets` / `lt_selrets` are not moved by any insertion.

## `tcc_ir_insert_instructions_before`

- hash: f769869b08
- status: draft
- report: licm-preheader-jump-label-skips-hoist.md, licm-hoist-moves-label.md, insert-orig-index-zero-alias.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Inserts `count` quads before `before_idx` and renumbers jump targets, switch tables, labels and frame scopes, so that every entry to the old `before_idx` lands behind the new code.

**Needs.**
1. The instruction array has room for `count` more quads.
2. `0 <= before_idx <= next_instruction_index`, `count >= 0`.
3. `new_q` does not point into `compact_instructions` (realloc and memmove would move it).
4. A jump inside `new_q` names its target by its index before the insertion (or a target below `before_idx`).
5. Every `JUMP`/`JUMPIF` and switch-table target at or after `before_idx` moves by `count`.
6. Labels (`goto *p`, `asm goto`) move with their instruction.
7. Each inserted quad has an `orig_index` that is no label's anchor and no other quad's.
8. Where entries to `before_idx` must run the new code, or must not skip it, the caller handles it, labels included.
9. Frame and exec scopes move as for `count` single insertions.
10. Other records held by instruction index (`lt_*`, `ab_*` and the like) are dead or unused by now.

**Checked by.**
1. 347-354
2. NOTHING (callers)
3. NOTHING (callers; those read pass local quads)
4. 361-374 shifts new jumps too; `vectorize.c` passes `exit_to` in old numbering
5. 361-390
6. 392-393 (`frame.c: tcc_ir_frame_scope_insert`); `label_resolve` then goes by `orig_index`, see 7
7. NOTHING (`sret_nrvo.c: nrvo_insert` takes a fresh index; `licm.c` and `global_deref_cse` do not: open reports)
8. NOTHING here. `licm.c: licm_run` checks jumps only (new report); `sret_nrvo.c` uses `tcc_ir_keep_label_ahead`; `loop_unroll_partial.c` retargets jumps and switch tables itself
9. 392-393
10. NOTHING (not traced)

**Tried.**
- 2, 3: read only.
- 7: `out/b.c` (computed goto), `out/c.c` (asm goto), label on a hoisted instruction: hit, known (`licm-hoist-moves-label.md`).
- 7: `out/g.c`, `memcpy` followed by an `asm goto` label: same, 18 of 30 lines; whether `mem_inline` inserted anything was not checked.
- 8: `out/e.c`, label on the preheader's jump: hit, new.
- 7, 8: `out/a.c` (memcpy, computed goto), `out/d.c` (global load loop): missed, the function never ran.
- 10: not run.

**Open.**
- Weak outside LICM: the other callers were mostly read, not run.
- `mem_inline.c: mi_emit_at` sets `orig_index = slot`, an instruction index that may duplicate another quad's; no program shows harm.
- Line coverage seen: 349-353 (growth) and 379-387 (switch tables) did not run in `out/g.c`.
- `stack_param_promote`, `sl_forward`, `exit_sink`, `frame_dfe` insertions were not attacked.
