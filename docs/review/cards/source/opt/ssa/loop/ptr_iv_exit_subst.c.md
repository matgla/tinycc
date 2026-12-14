# source/opt/ssa/loop/ptr_iv_exit_subst.c

## `ptr_iv_exit_subst_loop`

- hash: 742a56eaeb
- status: draft
- report: ptr-iv-exit-subst-step-in-inner-loop.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a counted loop with a pointer IV V (local-address init, constant step), replaces reads of V after the loop's exit
target by `&local + init + step*trip_count`, retiring each V at a redefinition, merge or backward jump; folds the entry guard and
CMPs that become constant.

**Needs.**
1. The counted exit (jmpif_idx) is the loop's only way out (no IJUMP/switch table, no other branch leaving).
2. V's step executes exactly trip_count times before the exit (once per iteration of the counter's loop, same side of the exit test as the counter step).
3. V has exactly one def in the loop, and it is that step (no other write in the loop).
4. V's value at loop entry is `&local+init_off`, from the entering path only.
5. final_off does not overflow 32 bits.
6. Reads after exit_target see V unchanged until the substituted instruction: no redefinition, merge point, or back edge in between.
7. A STORE through V's deref and a lval-dest are not taken for defs/reads wrongly (operand tag STACKOFF = value read).
8. The entry-guard CMP/JUMPIF removed is proven never taken (trip_count > 0) and targets past the loop.
9. trip_count is correct (counter IV, cond, signedness, wrap).
10. V is not address-taken / not written through memory elsewhere.

**Checked by.**
1. 280-289 (all other jumps must stay inside the loop; IJUMP/SWITCH_TABLE rejected).
2. NOTHING for "same side of the exit test" (step_ok = dominates latch only, ptr_iv_exit_subst.c piv_step_dominates_latch) and NOTHING for "not in an inner loop".
3. 308 ptr_iv_unique_loop_def; 296 ptr_iv_find_loop_step (ADD self or copy-through).
4. 312 ptr_iv_find_init (stops at a jump target; preheader in entry pred: piv_try_candidate).
5. 316-318.
6. 381-383 (jump target), 412-423 (redef), 425-431 (back jump).
7. 130/136 tag checks; 414.
8. 273 trip_count > 0, 349 target check; the guard NOPing at 351 relies on the CMP/JUMPIF pair adjacent.
9. compute_trip_count (other function).
10. NOTHING here (vreg of type VAR required in ptr_iv_find_loop_step 39; address-taken locals are not vregs, not tried).

**Tried.**
- Condition 2, exit test mid-loop: out/a1.c, HIT (report 1). out/a2.c (test first, step after both) same.
- Condition 2, step in inner loop: out/b1.c, HIT (report 2).
- Conditional step (`if(n>9) continue; p+=3`): out/b3.c same, but code hardly ran (find_init/step_ok rejected).
- Condition 6 with `if(n>2) p-=1` after the loop: out/b2.c gave a hit but at ssa:loop_const_sim (empty output at O2/Os), not this function (stays with the pass off).
- Condition 10: not tried.
- a2, a3 ran 76-79 of 129 lines and were same; a4 (conditional step with two arms) never reached find_init.

**Open.**
- Condition 10 and condition 9 not reviewed. Lines 335-370 (guard NOP) never ran in any program.
- out/b2.c (loop_const_sim returns empty output at O2/Os) and out/b4.c (loop_unroll, 77 vs 102) hit other passes; b4 may be loop-unroll-drops-final-counter-value.md; not analysed.
- A first array-initialising loop in the same function defeats ptr_iv_find_init (jump target stop): use a noinline fill().
- 2026-12-04 (Claude Opus 5.5): body changed (697ba3b79f -> 742a56eaeb) by 9f0d45dcd1: the pointer step and the counter step must be on the same side of the exit branch (dominance of the exit block; ptr-iv-exit-subst-step-after-exit-test, closed).
- 2026-12-04 (Claude Opus 5.5): `ptr-iv-exit-subst-step-after-exit-test.md` closed: fixed by 9f0d45dcd1; its test 992_ptr_iv_exit_midloop_step.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `ptr_iv_find_loop_step`

- hash: 04f73f80bc
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For instruction `instr_idx` inside the loop, says whether it is a pointer/counter step `V = V + #step` (directly or in the copy-through form `T = V; V = T + #step`) and returns V and the step.

**Needs.**
1. The instruction is an ADD with an immediate, non-zero step and a VAR-typed vreg dest.
2. Direct form: dest is also src1.
3. Copy-through form: the nearest non-NOP before the ADD (within 3 slots, inside the loop) is `T = V` with T = ADD's src1 and V = ADD's dest.
4. Copy-through form: the `T = V` copy is executed on every path that reaches the ADD (no entry between the copy and the ADD).
5. Copy-through form: T is not redefined between the copy and the ADD (vacuous: they are adjacent among non-NOPs).

**Checked by.**
1. lines 35-36, 39-40, 41-42, 44-45
2. line 47
3. lines 54-62 (NOPs skipped, window `instr_idx - 3`, `loop->start_idx` bound)
4. NOTHING (a NOP that is skipped at line 56 can be a join; an `is_jump_target` on the copy is harmless, one between copy and ADD is not)
5. lines 56-59 (any other non-NOP in between returns 0)

**Tried.**  (4) `out/p2.c` (first form): `T = V; L: V = T + 1;` with `if (c) goto L` in the loop: the label pins V in memory, the IR became a LOAD and an ADD through a user variable, no step was matched, verdict same. A goto into the expression that produces the copy (`V = V + ({ L: 1; })`) is rejected by the hosts as an invalid jump. The copy and the ADD come from one expression, so no program was found that puts a label between them; the in-file test shapes keep them adjacent.

**Open.**  Whether a pass before this one (`ssa:loop_rotate`, `ssa:loop_guard_elim`, DCE) can leave a join NOP between a `T = V` copy and its ADD.

## `piv_is_def_of`

- hash: bb21a60e78
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether `q` writes vreg `vr` as a value (not a STORE through `vr`'s deref); "no" is always safe for every caller.
**Needs.**  none beyond the types and the IR rule that a value-write has `has_dest` and the vreg in its dest (lines 75-81).
**Checked by.**  lines 75-78, 80-81. Tried: nothing (ran in every program of this card, 9 of 10 lines). Open: nothing.

## `ptr_iv_find_init`

- hash: 03049b2ff4
- status: draft
- report: ptr-iv-find-init-scans-past-jump-target-preheader.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Walking back from the preheader, returns the frame slot (`off`, `is_param`, `btype`) whose address was assigned to `vreg` before the loop, and the index of that ASSIGN.

**Needs.**
1. The def found is the one in force when the loop is entered: no other def and no control-flow join (jump target) between it and the loop, on the path taken.
2. The def is an ASSIGN whose source is a value-read (not a store target, not a deref) of a frame slot with no vreg base.
3. The preheader lies on the entering path (single-entry loop) and nothing between the preheader and the loop redefines `vreg`.

**Checked by**
1. lines 92-93 for a jump target strictly before the preheader; NOTHING for a jump target on the preheader itself
2. lines 97-100
3. `ptr_iv_exit_subst.c: piv_try_candidate` (lines 496-521) for the single-entry and preheader-block checks; the walk from `preheader_idx` down (line 90) for a redefinition

**Tried.**  (1) is false: `out/p1.c`, `if (c) { V = m[1]; }` directly before a constant-trip loop; the label sits on the preheader (`V0 <-- #0`), the walk returns the skipped `V = m[1]`. c=0 prints 10 instead of 2 at -O1/-O2/-Os; judged hit. `out/p6.c`: an init through a pointer variable (`V = p`, a LOAD) is refused at line 98, as it must be.

**Open.**  The init must be an ASSIGN of a frame address; an LEA (`V = &a[2]`) is refused (line 98), so only `V = array` reaches the substitution. That is conservative, not a bug.

## `ptr_iv_unique_loop_def`

- hash: 46cc9aeb55
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether `def_idx` is the only value-write of `vreg` in the loop's instruction span.

**Needs.**
1. The span `[start_idx, end_idx]` covers every block of the loop, also those laid out after the latch.
2. Every value-write shows up as a def (memory writes through the vreg do not count, correctly).

**Checked by.**
1. `ptr_iv_exit_subst.c: piv_try_candidate` lines 524-535
2. `piv_is_def_of` lines 75-81

**Tried.**  nothing beyond `out/p1.c`, `out/p6.c`, `out/p11.c` (5 of 6 lines, no program with a second def). Open: nothing.

## `ptr_iv_subst_uses_in_instr`

- hash: 8fbfd12651
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Replaces the value-reads of `vreg` in instruction `idx` (src1 and src2, STACKOFF-tagged form only) by the operand `repl`; returns how many.

**Needs.**
1. `repl` is a frame address with a 32-bit offset: the caller's `init_off + step * trip_count`.
2. The instruction is only reached with `vreg` holding its final value (live, no redefinition, no join since the exit target).
3. A STACKOFF-tagged read of the vreg is a value-read; a deref (VREG tag) is left alone.
4. The replaced operand keeps `is_param` and `btype` of the init.

**Checked by.**
1. caller `ptr_iv_exit_subst_loop` lines 330-332 and 410-413
2. caller lines 395-437 (join, redefinition) and 439-445 (backward jump)
3. lines 130, 136 (the tag test)
4. lines 412-413 of the caller

**Tried.**  (2) is the walk's job, see `ssa_opt_ptr_iv_exit_subst` below; `out/p8.c` shows a join NOP right after the exit target retiring the pivs (the later CMPs keep `V2`). Open: nothing here.

## `piv_resolve_frame_addr`

- hash: ae369c997e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For an operand of a CMP at `at`, returns the frame slot it addresses (`off`, `is_param`), chasing defs only in `[exit_target, at)` through ASSIGN, LEA of a frame slot, and ADD/SUB by an immediate; "no" is safe.

**Needs.**
1. The def found by the linear backward scan is the one in force: no join between `exit_target` and `at`, and the same for every recursive range `[exit_target, j)`.
2. A LEA is accepted only when its source is a frame slot with no vreg base and not a store target.
3. ADD/SUB: the second source is an immediate and the folded offset fits in int32.
4. `is_param` survives the fold unchanged, and two operands with equal `off` and `is_param` are the same address (frame slots of params and locals do not overlap).

**Checked by.**
1. caller walk, lines 395-397 (`is_jump_target` retires all pivs before a CMP can be substituted); ranges at lines 163, 180-181, 188-189
2. lines 172-174
3. lines 186-187, 195-196
4. lines 155, 176, 198 for the flag; NOTHING for the non-overlap of the two offset spaces (IR convention)

**Tried.**  (4) no program: both operands of a folded CMP came from locals in `out/p11.c` (19 of 26 lines of the fold, 21 of 44 here). A LOAD as def (pointer read from memory, `out/p8.c` `*pp`) falls to line 201 and returns 0.

**Open.**  A param-area address plus an offset keeps `is_param`; untested because a parameter array cannot be named in C.

## `piv_fold_substituted_cmp`

- hash: b822cc13d9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  After a CMP operand was substituted, if both operands resolve to the same frame slot and the CMP is followed by a JUMPIF, turns the pair into an unconditional JUMP (taken) or two NOPs (not taken).

**Needs.**
1. Both operands are the same address (equal `off` and `is_param`).
2. The CMP is followed by its own JUMPIF and nothing else reads its flags.
3. The token evaluated with two equal values is an order compare (==, !=, <=, >=); `evaluate_compare_condition` returns below zero for anything else.
4. Turning JUMPIF into JUMP keeps the target operand at the same pool slot (both ops have the dest at offset 0) and leaves the jump-target flags of the CFG consistent.
5. The CMP is not a jump target itself.

**Checked by.**
1. lines 218-225
2. line 213 for the JUMPIF following; NOTHING for a second conditional jump on the same CMP
3. lines 229-231
4. `tcc_ir_set_dest` (`ir_op_imm`/pool layout) and caller line 420-422, which reports the CFG change so the CFG is rebuilt
5. caller line 395

**Tried.**  (2) `out/p11.c`: three CMP/JUMPIF pairs in a row after the loop (`p != &b[64]`, `p == &b[63]`, `p == &b[64]`), the first folded taken/not-taken as the source says, same verdict; the IR in every dump of this card has one JUMPIF per CMP. No program reaching the fold with unequal proven offsets (line 224 refuses them).

**Open.**  Lines 240 (not-taken branch) did not run in any program here; whether a JUMPIF can share a CMP's flags is an IR question not checked in `tccir.h`.

## `piv_step_dominates_latch`

- hash: 27156c274b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether the instruction is in a loop member block that dominates the latch block (then it runs exactly once per iteration, latch included); "no" is safe.
**Needs.**  none beyond the CFG: `instr_to_block` valid and the dominator tree computed (`ssa_opt_ptr_iv_exit_subst` line 555); checked at lines 463-468.
**Tried.**  nothing. **Open.**  "Once per iteration" assumes the header-to-latch traversal is acyclic; a step inside an inner loop is the open report named on `piv_same_exit_side`.

## `piv_same_exit_side`

- hash: ec69b22f7f
- status: draft
- report: ptr-iv-exit-subst-step-in-inner-loop.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether the pointer step and the counter step are on the same side of the exit branch's block (both dominate it or neither does).

**Needs.**
1. Each traversal that reaches the exit branch runs a dominating step exactly once (no inner loop between).
2. The exit JUMPIF's block is the only place the counted exit leaves the loop.
3. `instr_to_block` is valid for the three indices.

**Checked by.**
1. NOTHING here (the comment lines 471-474 assert it)
2. `ptr_iv_exit_subst.c: ptr_iv_exit_subst_loop` lines 287-296 plus `find_loop_exit_condition`
3. lines 481-482

**Tried.**  nothing new: (1) is the open report (a pointer step inside an inner loop against an outer counter), not reproduced again. The mid-loop exit shapes (test 992) are what lines 478-484 were written for and ran in every program here (8 of 9 lines).

**Open.**  Only the open report.

## `ssa_opt_ptr_iv_exit_subst`

- hash: 031f71cf94
- status: draft
- report: ptr-iv-exit-subst-deletes-user-guard-on-counter.md, ptr-iv-find-init-scans-past-jump-target-preheader.md, ptr-iv-exit-subst-step-in-inner-loop.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Driver: while the CFG changed (at most `SSA_PTR_IV_EXIT_SUBST_MAX_PASSES` times), builds the CFG and dominators, lists back-edge candidates and runs `piv_try_candidate` on each until one changes the CFG; returns the number of substitutions and CFG changes.

**Needs.**
1. Candidates are natural loops with a dominating header (so member collection terminates).
2. `member` is sized to the CFG of this pass and freed; the CFG is freed on every exit.
3. A CFG change stops the sweep over the candidates and forces a rebuild.
4. The per-candidate conditions: single entry, all member preds inside, preheader in the entry predecessor.

**Checked by.**
1. `loop_cand.c: fie_collect_cands` line 35
2. lines 562, 575, 578
3. lines 563, 572-573, 580-581
4. `piv_try_candidate` lines 496-521

**Tried.**  The driver itself: `out/p0.c`, `out/p6.c`, `out/p8.c` to `out/p11.c`, same verdict, no leak or hang seen. Inside its callees two bugs were hit: `out/p1.c` (the walk of `ptr_iv_find_init` through a label on the preheader) and `out/p5.c` (`ptr_iv_exit_subst_loop` lines 349-366 delete a user compare on the counter in front of the loop; 5 becomes 60).

**Open.**  The guard deletion at `ptr_iv_exit_subst_loop` lines 349-384 is outside this group's functions but only reached through this driver; `out/p3.c` hits the same missing condition in `lcs_fold_region` (`const_sim.c` 1983-2002), which is filed in the same report.

## `piv_try_candidate`

- hash: 1edb362edd
- status: draft
- report: ptr-iv-exit-subst-asm-goto-exit.md, ptr-iv-exit-subst-address-taken.md, ptr-iv-exit-subst-counter-address-taken.md, ptr-iv-exit-subst-forward-branch-taken-as-exit.md, ptr-iv-exit-subst-exit-target-join.md, loop-elim-removes-endless-goto-loop.md, ptr-iv-exit-subst-deletes-user-guard-on-counter.md, ptr-iv-exit-subst-step-in-inner-loop.md, ptr-iv-find-init-scans-past-jump-target-preheader.md, loop-unroll-ignores-address-of-counter.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  For a single-entry natural loop (header_b, latch_b) it builds a flat IRLoop and lets `ptr_iv_exit_subst_loop` replace post-loop reads of a stepped pointer by its final frame address; returns the number of substitutions.

**Needs.**
1. header_b dominates latch_b and no label-address block is in the loop.
2. The loop is entered only through the header, from one outside predecessor.
3. `preheader` lies on the entering path, and the pointer's init found from it holds on every entry.
4. The flat range [start, end] covers every member, or a member outside it makes the loop rejected.
5. Non-member code inside the range is not taken for loop code in a harmful way.
6. The exit test found is the loop's real exit.
7. The counted exit is the only way out.
8. The exit target is reached only from that exit.
9. The pointer step and the counter step run once per iteration, on the same side of the exit.
10. Nothing else writes the pointer or the counter, in the loop or between it and a substituted read.
11. A deleted pre-loop compare is the loop's own zero-trip guard.

**Checked by.**
1. loop_cand.c: fie_collect_cands (line 35)
2. 497-508
3. 520; the init itself in ptr_iv_find_init (known report: preheader that is a jump target)
4. 529-532; below start: helper lines 293-295 reject the jump that would reach such a member
5. NOTHING
6. NOTHING (known: loop-elim-removes-endless-goto-loop.md; hit here too, out/d1.c: want 24, got 21)
7. helper 287-296, but not asm goto (new)
8. NOTHING (new; helper line 395 covers only j > exit_target)
9. helper 316, 319 (inner loop: known report)
10. helper 322 for direct defs in the loop, 426-436 after it; address taken: NOTHING (new)
11. NOTHING (known report)

**Tried.**
5: a3.c, b1.c, b2.c, b3.c (break from a member laid out after the exit block): same.
4: a1.c, a2.c (member before the header): same.
2: h3.c (asm goto into the loop): missed, pass not reached.
8: h1.c (for loop), h4.c (asm goto to the exit label): same; h2.c (do-while): hit.
10: e3.c (store through a local `int **`), i2.c (volatile pointer): same.
7: e4.c (longjmp out): same.

**Open.**  Lines 516 and 519-521 (preheader skip and rejection) never ran. A computed goto from outside the loop to the exit label was not tried. 32-bit overflow in compute_trip_count and find_induction_vars_ex was not reviewed.
