# source/opt/flat/loop/decrement_carry.c

## `dtc_try_region`

- hash: 891a59859d
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  Returns 1 after rewriting one counted-down `for (; V >= K; V -= K)` loop in place: the latch `V -= K` moves below the latch CMP and a copy of it is inserted between the guard CMP and the guard JUMPIF, so both CMPs read the pre-decrement value; when `V` is read after the loop it also inserts `V += K` at the common exit, otherwise every exit leaves `V` one K lower. Returns 0 and changes nothing when the shape or the conditions do not hold.

**Needs.**

1. The region ends in a JUMPIF back to the loop header whose condition is one of UGE/UGT/GE/GT.
2. The CMP that back-edge reads is the last real instruction before it (only NOP/ASSIGN in between), and it compares a plain 32-bit, non-volatile, non-deref register V against a nonzero immediate K.
3. The latch's decrement is exactly one in-place `V = V - K` with the same V and the same K, and it is not a 64-bit op.
4. Between that SUB and the latch CMP there are only ops that do not branch, are not branch targets and do not mention V, so the SUB can move below them.
5. Directly in front of the loop sits the zero-trip guard: a JUMPIF with the negated condition that jumps past the loop, fed by a CMP of the same V against the same K.
6. The loop is entered only through that guard: the header's predecessors are exactly the latch's block and, through NOP padding, the guard's block, and the guard's block is not part of the loop.
7. The guard runs once per entry into the loop: no edge from inside the loop reaches the guard's block.
8. No instruction in the loop, or between the guard CMP and the loop, reads V except the guard CMP, the latch CMP and the SUB.
9. No instruction there writes V except the SUB.
10. Every exit leaves V exactly one K lower than in the source loop, so either V is dead on every path after the loop, or the `V += K` fixup restores it.
11. When the fixup is needed, both exits (the guard's jump and the latch's fall-through) must land on one block, and that block must have no other predecessor.
12. When the fixup is needed, no other edge may leave the loop (no break, no switch, no computed goto), or that exit would carry the shifted V with no fixup.
13. The fixup must be placed before the first reader of V and must run on both exits.
14. The three inserts must not fail halfway, or the loop is left with its decrement removed.
15. The inserted SUB must compute the same comparison as the CMP it follows (same V, same K, same width), or the codegen CMP skip would compare different flags.
16. The rewrite must not be applied twice to the same loop.

**Checked by.**

1. 115-141.
2. 144-157.
3. 161-181.
4. 162-176 and `dtc_window_op_ok` 25-53.
5. 185-206.
6. 211-230.
7. NOTHING in this function; the caller guarantees it — `lcs_run_outermost` offers only outermost loop headers, so a cycle through the guard would make this loop an inner one, and `lcs_cand_span` rejects a loop entered in the middle. Tried f3, f9 (see Tried).
8. 301-310.
9. 311-313.
10. 240-255 — this is the test that is wrong: a redefinition of V on one path only stops the scan and the fixup is dropped. See the report.
11. 262-267 and 271-283.
12. 286-298.
13. 335-350.
14. 322 (`tcc_ir_pool_ensure`) plus `insert_instr_at`, which grows the instruction array itself; `tcc_ir_pool_ensure` exits on OOM, so the `return 0` paths at 325, 328 and 342 are unreachable.
15. V and K are checked (152, 167-169, 202-204); the operand widths of the two CMPs and of the SUB are NOT compared — NOTHING. Tried f5, f7, f13, f14: the pattern never matches for a narrow counter, so the condition could not be made false.
16. NOTHING; after the rewrite the guard CMP is followed by a SUB and the latch CMP by a SUB, so the pattern no longer matches and `lcs_run_outermost` re-offers the loop harmlessly.

**Tried.**

- f1_cond_redef.c: **hit** — `if (c) n = 5;` after the loop, then `return n + r`: the scan stops at the redefinition, no fixup, `17 20 3` becomes `13 20 -1` at -O1/-O2/-Os.
- f2_other_arm.c: **hit** — the same with the read in the other arm of the `if`: `17 15 3` becomes `13 15 -1`.
- f3_backexit.c: missed (6 lines) — `goto` from the body to a label before the loop that reads the counter; an earlier pass rotates the loop, the back edge becomes an unconditional JUMP.
- f9_backexit2.c: missed (dump only, same rotation) — the same with the label inside a preceding `if`.
- f4_break_read.c: same (80 lines) — `break` plus a read after the loop: declined at 275, the exit block has three predecessors.
- f6_continue.c: same (118 lines) — `continue` to the SUB: the rewrite fires with the fixup, the trip count is unchanged.
- f8_two_loops.c: same (120 lines) — two loops on one counter: the first gets the fixup, which feeds the second loop's guard.
- f10_window.c: same (119 lines) — a comma increment puts `r += 1` in the window; it moves above the SUB, the fixup is right.
- f11_window_call.c: missed (28 lines) — a call in the window: declined at 174.
- f21_window_read.c: missed (28 lines) — a window op that reads the counter: declined at 174.
- f12_cond_read.c: same (120 lines) — the read after the loop is conditional (`if (c) r += n;`) with no redefinition: the scan sees it, the fixup is inserted and is right.
- f15_guard_two_preds.c: same (118 lines) — the guard's block has two predecessors, both outside the loop.
- f16_sibling_body_read.c: same (123 lines) — the second loop's body reads the counter and is left alone; the first loop gets its fixup.
- f17_signed.c: same (118 lines) — signed `>=` with negative counters, TOK_GE to TOK_LT.
- f18_ugt.c: same (120 lines) — unsigned `>`, TOK_UGT to TOK_ULE.
- f19_exit_extra_pred.c: same (120 lines) — a `goto` into the exit block gives it a third predecessor: the first loop is declined, the second still gets its fixup.
- f20_body_write.c: same (99 lines) — the body writes the counter: declined by the audit at 311-313.
- f5_short.c, f7_ushort.c, f13_short_local.c, f14_uchar_local.c: dump only, not judged — a `short`, `unsigned short`, `unsigned char` or `signed char` counter lives in a stack slot and the loop is rotated, so the pattern never matches.

**Open.**

- The gap between the latch CMP and its JUMPIF (NOP/ASSIGN only) is not checked for branch targets, and neither is the SUB at s. A jump to s is a `continue` and is harmless, because the shift applies to every path through the loop; a jump into the CMP..JUMPIF gap would already read stale flags in the source IR. No C program producing one was found.
- `lcs_run_outermost` keeps using its CFG and member array after a rewrite has shifted the instruction indices, so the later candidates of the same pass see stale spans. `dest_imm(latch_jmpif) != header_idx` rejected them in the shapes tried (f8, f16), so no wrong rewrite was produced, but the hazard is in the caller, not here.
- The reads_after hole also has a variant where the read sits in a block laid out before the loop and is reached by a backward exit edge. It was not reached: such a loop is rotated first (f3, f9). A reachability-based liveness test would cover it.
- `tcc_ir_pool_ensure(ir, 9)` is called after the old SUB has already been NOPed, so a failing insert would leave a half-applied loop. Unreachable today because the pool ensure exits on OOM.
- 2026-12-04 (Claude Opus 5.5): body changed (7aa5e9ceab -> 891a59859d) by f98f12d44b: the counter audit is a CFG analysis (`dtc_audit_counter`: reads reachable from any exit, a redefinition hides the value only on every path; a fixup only at a block every way out passes through), replacing the linear scan that stopped at the first redefinition (dtc-exit-value-lost-after-redefinition, closed). Conservative inside cycles after the loop (a read there counts as live).
- 2026-12-04 (Claude Opus 5.5): `dtc-exit-value-lost-after-redefinition.md` closed: fixed by f98f12d44b; its test bug_dtc_exit_redef_after_loop.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `dtc_audit_counter`

- hash: f3923b387b
- status: draft
- report: dtc-split-guard-live-read.md
- by: Kimi-K3.1-Pro, 2026-12-04
- kind: fact

**Says.** Returns whether a read outside the loop can observe the counter value left by the loop and, when a fixup is needed, whether the guard and latch have one exclusive exit block where that fixup can run.

**Needs.**
1. The CFG, instruction map, membership, and guard/latch indices describe the current IR, and every exit edge is represented.
2. Post-loop liveness includes both semantic exits: every edge from a loop member and the zero-trip guard edge, even when its target differs from the latch fallthrough.
3. `after` is the transitive CFG closure of those exits, independent of layout, and loop members are not mistaken for post-loop readers.
4. Every value read and independent redefinition of V is recognized; self-dependent writes remain readers, and a redefinition hides only later reads on paths through it.
5. `killed[b]` is true only when every path from an exit to b's entry redefines V; exit roots stay live and cycles cannot become killed vacuously.
6. `live_after` is set whenever any reachable non-member read can still observe V, and otherwise the caller may omit the fixup.
7. `single_exit` requires one valid common guard/latch target, no additional exit root, and no predecessor other than the guard/latch paths; `exit_idx` must denote that block's entry.

**Checked by.**
1. `source/opt/ssa/loop/loop_cand.c:129-172` (`lcs_cand_span`), `source/ir/cfg.c:225-358` (`tcc_ir_cfg_build`), and `decrement_carry.c:307-455` (`dtc_try_region`).
2. NOTHING — `decrement_carry.c:154-168` visits only member successors; the guard target is not seeded. Confirmed by `dtc-split-guard-live-read.md`.
3. `decrement_carry.c:154-182` and the member exclusion at `decrement_carry.c:242-244`.
4. `decrement_carry.c:92-112`, `decrement_carry.c:184-195`, `decrement_carry.c:237-249`; in-loop accesses are rejected by `decrement_carry.c:442-455` (`dtc_try_region`).
5. `decrement_carry.c:197-232`: roots are skipped, non-roots require every reachable predecessor to be killed or redefine V, and iteration computes the least fixed point.
6. `decrement_carry.c:237-250` and `decrement_carry.c:437-440` (`dtc_try_region`).
7. `decrement_carry.c:259-280`, with NOP-pad predecessor resolution at `decrement_carry.c:64-90`; insertion at that target is in `decrement_carry.c:470-490` (`dtc_try_region`).

**Tried.**
- `out/dtc01_basic_exit.c`: same (83/90 lines); common-exit fixup on zero-trip and multi-trip paths.
- `out/dtc02_later_loop_redef.c`: same (88/90); a redefinition in a later loop does not hide the zero-trip-path read.
- `out/dtc03_break_exit.c`: same (60/90); an additional break exit with a live counter.
- `out/dtc04_asm_goto_exit.c`: same (60/90); an additional asm-goto exit with a live counter.
- `out/dtc05_conditional_redef.c`: same (86/90); redefinition on only one arm.
- `out/dtc06_shared_exit.c`: same (72/90); loop exit shared with an outside arm.
- `out/dtc07_backward_read.c`: same (83/90); post-loop read laid out before the loop.
- `out/dtc08_redef_all_arms.c`: same (88/90); independent redefinitions on every arm exercise `killed` propagation.
- `out/dtc12_self_update_after.c`: same (83/90); self-dependent post-loop update remains a read.
- `out/dtc13_switch_default_exit.c`: same (72/90); side exit selected by a compare-form switch.
- `out/dtc14_switch_case_exit.c`: same (72/90); case-selected side exit.
- `out/dtc15_external_goto_exit.c`: same (78/90); external predecessor reaches the rejection at line 276.
- `out/dtc16_computed_goto_after.c`: same (84/90); computed-goto edges after the loop.
- `out/dtc19_asm_input_after.c`: same (83/90); inline-asm input reads the exit counter.
- `out/dtc20_asm_input_body.c`: same (82/90); inline-asm input reads the counter in the body.
- `out/dtc23_split_guard_live_read.c`: hit; `f(3)` becomes `4294967295` instead of `3` at O1/O2/Os, reported in `dtc-split-guard-live-read.md`.

**Open.** The complete function (lines 134-286) was reviewed. `dtc09`, `dtc10`, `dtc11`, `dtc17`, `dtc18`, `dtc21`, and `dtc22` were `missed` (0/90), so their computed-goto-in-body, address-taken, narrow-counter, and dense-switch-table variations provide no evidence. No known bug was met.
- 2026-12-04 (Claude Opus 5.5): dtc23_split_guard_live_read.c re-judged `hit`, irexec names ssa:decrement_to_carry; report kept as dtc-split-guard-live-read.md.

## `dtc_window_op_ok`

- hash: 1bfc23dab5
- status: draft
- report: dtc-accum-operand-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if q may sit between the latch SUB and CMP while the SUB is moved after the CMP: no control flow/call/asm, not a jump target, no mention of V.

**Needs.**  1. no branch/call/return/asm op in the window
2. q is not a jump target
3. V is not dest, src1 or src2
4. V is not any other operand (MLA/FMA/SMLA accumulator, indexed scale)

**Checked by.**  1. lines 27-41
2. line 45
3. lines 47-52
4. NOTHING

**Tried.**  4: out/mla_window.c (MLA reading V after the SUB): same, rewrite correct because the window is the body and the shift is consistent; the real failure is a read before the SUB, out/mla_body.c (hit), see dtc-accum-operand-unchecked.md.

**Open.**  Other 4th-operand ops (FMA, SMLA, indexed scale) not run.

## `dtc_counter_operand_ok`

- hash: 91c6203b09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if op is a plain 32-bit non-volatile vreg, not a deref.

**Needs.**  none beyond the types

**Checked by.**  trivial (lines 60-61)

**Tried.**  nothing needed.

**Open.**  nothing.

## `dtc_block_is_nop_pad`

- hash: 076750cdc8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if block b is in range and holds only NOPs (an empty block counts as pad).

**Needs.**  none beyond the types

**Checked by.**  trivial; a wrong yes only widens the pad chain, which the caller still checks against guard/latch blocks

**Tried.**  nothing needed.

**Open.**  nothing.

## `dtc_resolve_through_nop_pad`

- hash: b4dcaf7058
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks up single-predecessor NOP-only blocks (max 4 hops) to the first real block, or -1.

**Needs.**  1. every skipped block has exactly one pred
2. the chain ends at a real block, not a cycle

**Checked by.**  1. line 85
2. hop limit at line 85

**Tried.**  nothing needed.

**Open.**  A NOP-only block with a hidden entry (address-taken label) has num_preds counted by the CFG; not tried.

## `dtc_op_reads_counter`

- hash: 4a25a373b6
- status: draft
- report: dtc-accum-operand-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if V is src1 or src2 of q.

**Needs.**  1. V is not read through any other operand (accumulator 4th operand)
2. V is not read through a dest lval base

**Checked by.**  1. NOTHING
2. NOTHING

**Tried.**  1: same gap as the report; out/mla_after.c did not form an MLA with V (copy T5 in between), so not shown. 2: not tried.

**Open.**  Post-loop accumulator read, store through V as pointer base.

## `dtc_op_redefines_counter`

- hash: b65948ba4c
- status: draft
- report: dtc-accum-operand-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if q writes V (non-lval dest) without reading V in src1/src2.

**Needs.**  1. dest V with an lval flag is a store through V, not a write
2. no source operand (incl. accumulator) is V

**Checked by.**  1. line 106
2. lines 108-111 (src1/src2 only; accumulator NOTHING)

**Tried.**  Accumulator case: a redefinition `V = a*b + V` through MLA would be taken as a kill; not constructed.

**Open.**  MLA with dest = accum = V after the loop.
