# source/machine/tccls.c

## `tcc_ls_initialize`

- hash: 41cb74958e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Zeroes/initialises the LS state and allocates a 64-entry zeroed interval table.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `tcc_ls_deinitialize`

- hash: 4f656cacc4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the LS buffers and nulls the sweep/live-regs pointers.

**Needs.**  1. ls was initialised (or zeroed) before; 2. not called twice on the same intervals pointer (intervals is freed but not nulled).

**Checked by.**  1. state.c: tcc_ir_free paired with tcc_ls_initialize in state.c:136. 2. NOTHING (intervals dangling after free; only caller frees the whole IR).

**Tried.**  2: read the single caller; the state is not touched afterwards.

**Open.**  nothing

## `tcc_ls_reset_scratch_cache`

- hash: c6375d844f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Invalidates the cached scratch live-register query.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `tcc_ls_clear_live_intervals`

- hash: f1271bdf3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Empties the interval table and drops the caller-save list, live-regs table and sweep.

**Needs.**  1. every table derived from intervals is dropped: caller_save_idx, live_regs_by_instruction, sweep, scratch cache.

**Checked by.**  1. lines 84-97 reset each of them; dirty_registers/spare_scratch_regs intentionally kept.

**Tried.**  ran in p1.c (lines 92-94 not reached).

**Open.**  whether dirty_registers should be reset: caller ra_write_results re-derives it, not checked.

## `tcc_ls_reserve`

- hash: 0d193f3b4e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Grows the interval table to at least count entries.

**Needs.**  1. count>0 effect only when larger; 2. size*sizeof does not overflow int/ulong; 3. new tail is not read before add_live_interval fills it.

**Checked by.**  1. line 105. 2. NOTHING (needs ~10^7 intervals). 3. add_live_interval writes all fields it sets; other fields of LSLiveInterval are not set there (not checked whether the struct has more).

**Tried.**  2: judged unreachable in practice, no program.

**Open.**  struct fields beyond those set in add_live_interval left uninitialised after realloc (the initial table is zeroed, grown ones are not).

## `tcc_ls_add_live_interval`

- hash: 25796b7395
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends an interval record with default r1/stack_location/flags and invalidates the sweep.

**Needs.**  1. room in the table: ensured by line 116-117 (doubling; size 0 would loop, but init is 64 and reserve only grows). 2. sweep invalidated: line 133.

**Checked by.**  1. 116-117. 2. 133.

**Tried.**  p1.c ran it (117 not reached).

**Open.**  uninitialised remaining fields after reserve growth.

## `tcc_ls_reg_type_stack_size`

- hash: aa63a3589f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a register type to its spill slot size in bytes.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `tcc_ls_compact_stack_locations`

- hash: c3b24acf7f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unweighted wrapper of the weighted compaction.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none; no program can run it: it has no caller in the tree (regalloc.c:927 calls tcc_ls_compact_stack_locations_weighted directly), so it is dead code.

**Open.**  nothing

## `slot_cold_first`

- hash: 6087b505ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator ordering slot indices by weight per byte ascending, ties by index.

**Needs.**  1. static slot_order_map set by caller; 2. no overflow: uint32*uint32 in uint64; 3. total order (ties by index).

**Checked by.**  1. line 246-248 sets it. 2. line 175 widths. 3. line 178.

**Tried.**  none, comparator is a strict total order.

**Open.**  nothing

## `tcc_ls_recompute_dirty_registers`

- hash: fff8b94125
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops callee-saved r4-r11 from dirty_registers when no live_regs_by_instruction entry uses them.

**Needs.**  1. live_regs_by_instruction covers every callee reg that any interval or codegen scratch use holds; 2. spare_scratch_regs kept; 3. float dirty untouched.

**Checked by.**  1. regalloc_phi.c: ra_build_live_regs_bitmap (includes DOUBLE_SOFT, COMPLEX_FLOAT) plus regalloc_post patches. 2. line 302. 3. not touched, VFP regs not in the table.

**Tried.**  not run by p1.c (needs a reverse move coalesce in regalloc_post.c, which calls it at line 2261 when `coalesced > 0`). Added in verification: out/v2.c (a 64-bit runtime value tied to an inline-asm output, `"=r"(o2) : "0"(v)`, the shape of tests/ir_tests/1001): same, 13 of 14 lines ran (not 288). out/v1.c (loop-carried copies) did not reach it.

**Open.**  whether a register used only by a post-bitmap codegen scratch push can be dropped is not examined.

## `ls_interval_live_mask`

- hash: aad8a8dac8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the core-register mask of an interval if it covers idx.

**Needs.**  1. only INT/LLONG intervals counted; 2. start/end compared as unsigned vs idx.

**Checked by.**  1. line 308: DOUBLE_SOFT and COMPLEX_FLOAT intervals (GPR pairs) are NOT counted, unlike ra_build_live_regs_bitmap, which does count them; callers (arm-thumb-gen.c 2020, 2626, 2699) OR in the bitmap, which covers it unless the bitmap is stale. 2. NOTHING for a negative start (int converted to uint32).

**Tried.**  p1.c: soft doubles with large frames and scratch needs, same at all levels. A negative start was not found in the sources read.

**Open.**  gap between this mask and the bitmap if codegen moves a DOUBLE_SOFT interval (codegen.c:1990 patches bitmap, so likely ok).

## `ls_sweep_cmp_start`

- hash: da4f402ca4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator on interval start as unsigned.

**Needs.**  1. static ls_sweep_cmp_intervals set before sort.

**Checked by.**  1. line 351.

**Tried.**  ran in p1.c.

**Open.**  a negative start sorts last and never becomes active.

## `ls_sweep_has_core_reg`

- hash: 8eea793b52
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: INT/LLONG interval has a core register in r0/r1.

**Needs.**  a pass that gives a register-less interval a register clears live_sweep_valid (stated in comment).

**Checked by.**  caller convention; add_live_interval and clear set valid=0; other passes not audited.

**Tried.**  ran in p1.c.

**Open.**  passes that assign registers after the sweep was built without clearing live_sweep_valid not audited.

## `ls_sweep_advance`

- hash: 3e2732a556
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Advances the sorted-by-start sweep so live_sweep_active holds register-holding intervals live at idx.

**Needs.**  1. interval start/end/regs unchanged since sweep built, except reg->mem; 2. idx>=0; 3. buffers sized n; 4. backward queries restart.

**Checked by.**  1. only the live_sweep_valid flag (add/clear) and the re-check in ls_interval_live_mask for reg loss; mutations of start/end in place NOTHING. 2. callers test idx>=0 (line 385, 403). 3. 347-348. 4. 360-363.

**Tried.**  ran in p1.c, 31 of 31 lines.

**Open.**  an in-place change of an interval's end/start or reg by a later pass (codegen.c:1990 moves register, r0 changes to another reg: mask re-read, fine).

## `tcc_ls_compute_live_regs`

- hash: f28ce5f9c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the mask of core registers held by intervals live at an instruction.

**Needs.**  1. covers all register-holding intervals; 2. negative idx path agrees with sweep.

**Checked by.**  1. see ls_interval_live_mask (DOUBLE_SOFT omitted). 2. line 385-389 linear scan vs sweep, same predicate.

**Tried.**  p1.c ran sweep path (386-389 not).

**Open.**  negative idx path not exercised.

## `tcc_ls_find_int_reg_holder`

- hash: 7fedfe0c74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the lowest-index plain INT interval (no addrtaken, no stack slot, r1 not a core reg) with r0 == r live at instruction_idx, or -1.

**Needs.**
1. The sweep list holds every core-register interval live at idx (rebuilt when live_sweep_valid is 0).
2. Any pass that changes an interval's reg set or adds an interval since the last query clears live_sweep_valid.
3. A negative idx gives -1 (the sweep needs idx >= 0).
4. An interval that matches is really in r at idx (spilled ones are excluded).

**Checked by.**
1. tccls.c: ls_sweep_advance (lines 366-380: start <= idx added, end < idx dropped; a backwards idx restarts at 345-363).
2. NOTHING in this function; regalloc_post.c sets live_sweep_valid = 0 after rewriting r0 (2066, 2234). Intervals added later are not covered by anything I found.
3. line 403.
4. line 410 (stack_location != 0 and addrtaken are skipped); line 416 checks the range.

**Tried.**  Two programs with loops, calls and register pressure (out/p1.c, out/p2.c): judge said missed, no function ran, so they prove nothing. Opus verification: out/q3.c (`__builtin_alloca(n)` with n used afterwards reaches it through tcc_gen_machine_vla_mop / reg_value_dies_here): same, 16 of 20 lines (409-413, 417 not). Condition 2 (an interval added after the sweep was built) was not exercised.

**Open.**  Whether an interval can be appended to ls->intervals after the sweep is valid, which would leave live_sweep_count stale. Whether a LLONG interval whose r0 == r and r1 is not a core reg can exist and be wrongly matched. Not looked at: the callers' use of the result.

## `tcc_ls_reg_held_by_other`

- hash: b735dff327
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if any interval other than skip, not in a stack slot, has reg as r0 or r1 and covers pos, else 0.

**Needs.**
1. Every interval with a register is in ls->intervals[0..next_interval_index).
2. reg is a real register number (>= 0); reg == -1 would match every interval with r1 == -1, which only errs on the safe side (reports held).
3. The scan agrees with the range version.

**Checked by.**
1. line 435.
2. NOTHING; callers pass di->r0 (backedge_phi_hoist.c: 206) without a check, and a false "held" only blocks a rewrite.
3. lines 440-444 against 464-469: same filter, same inclusive bounds.

**Tried.**  Opus verification: out/q3.c (bubble sort and a 64-bit multiply-add loop: tcc_ir_opt_backedge_phi_hoist calls it): same, 11 of 12 lines (441 not).

**Open.**  A float or double interval with r0 in 0..15 is counted (the reg_type is not tested); this is conservative.

## `tcc_ls_reg_held_by_other_range`

- hash: b82bb20b44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a malloc'd array where held[k - start] is nonzero if another claimant holds reg at k, for k in [start, end].

**Needs.**
1. len == 0 when start < 0 or end < start; then no delta[] write happens (loop condition len > 0) and held is never read.
2. For each counted interval lo >= start and hi <= end, so the index hi - start + 1 <= len, inside delta (len + 1 ints).
3. Same filter as tcc_ls_reg_held_by_other.
4. The caller frees the result.

**Checked by.**
1. line 458 and the loop condition at 461.
2. lines 466-469 (clamp to [start, end] and skip when lo > hi).
3. line 464 is the same test as 440/442.
4. regalloc_post.c: both callers; not read to the end of the function.

**Tried.**  Opus verification: out/q4.c (a loop of copies read through a pointer after the loop: tcc_ir_move_coalescing): same, 13 of 19 lines (466-471, the counting of another claimant, not run). Read the arithmetic with start >= 0 and end >= start, no overflow in the index.

**Open.**  The caller's clamp of end to tbl_size - 1 can give end < start when start >= tbl_size; then len is 0 and the caller's loop does not run, which is fine. held is uninitialised when len == 0 (malloc of 1 byte), never read.

## `tcc_ls_find_free_scratch_reg`

- hash: eee65fc401
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a core register (R0-R3, R12, a spare callee-saved, or R14 in a non-leaf function) not live at the given instruction and not in exclude_regs, or PREG_NONE.

**Needs.**
1. SP, PC (and LR in a leaf function) are never returned.
2. Every register held by a live interval at the instruction (incl. spilled-with-register intervals, both halves of a pair) is in the live set.
3. The cached interval scan is not stale: intervals' registers do not change after the cache is filled for that idx.
4. The sweep's active list is complete (intervals that gain a register get live_sweep_valid = 0) and handles a decreasing idx.
5. The returned register is in exclude_regs' complement (exclude honoured on every return path, including spare and R14).
6. A callee-saved spare is returned only if it is saved in the prologue (spare_scratch_regs in dirty_registers).
7. Intervals ending at idx count as live (an operand read at idx is not clobbered).

**Checked by.**
1. 489, 496 (R13, R15); 491-494 (R14 for leaf); returns at 529/536/542 only R0-3, R12 or spare bits.
2. 510 (bitmap) | 516 (fresh scan, ignores stack_location); ls_interval_live_mask 311-314 (r0 and r1).
3. tccls.c:76 tcc_ls_reset_scratch_cache called at regalloc.c:845 and codegen.c:7592; codegen.c:1999 changes only reg->reg before codegen.
4. tccls.c:360-363 (restart), regalloc_post.c:2066 and 2234 clear live_sweep_valid; codegen.c:2437 demotion only removes a register.
5. 484, 524, 533, 539 and 545 all test against live_regs, which starts as exclude_regs.
6. codegen.c:2671 and 7581 put spare bits into dirty_registers.
7. ls_interval_live_mask 310 (end >= idx), tccls.c:369/376.

**Tried.**  Nothing is NOTHING. Eight loop programs with 8-9 live values, calls in the loop, 64-bit values, struct returns, varargs (out/a1,a3,a4,b1-b4, a2): all "same", lines 489-541 and 545-549 ran, the code mostly ran.
- Did not run: 542 (spare register) in any program. 552 (no register available, PREG_NONE) did run, in a1, a3, a4, b1, b4 (verifier, from the verdicts). The judge showed "same" for all.

**Open.**  Line 542 (the spare scratch return) was not reached by any program; the none-available path (552) ran. The cache-staleness (3) rests on reading the code, not on a program. The VFP/float-type intervals are skipped by design (reg_type check); a soft-float float interval in a core register was not tried. The callers' use of the result (arm-thumb-scratch.c, arm-thumb-call.c) was not reviewed.
