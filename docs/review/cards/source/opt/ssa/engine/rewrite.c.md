# source/opt/ssa/engine/rewrite.c

## `ssa_opt_rewrite_phi_operand`

- hash: 3fe81c1481
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Renames `old_vr` to `new_vr` in operand `slot` of the first phi of `block` that still holds `old_vr` there.

**Needs.**
1. Every live phi operand holding `old_vr` has its own (block, slot) record in `old_vr`'s use list.
2. Records stay right when phi operands are shifted down by a dropped edge.
3. Removing a phi or operand removes no record that a surviving operand needs.
4. With several phis in a block holding `old_vr` at one slot, each of them gets renamed.
5. A stale record (no matching operand) does no harm.
6. `old_vr != new_vr`.
7. `block` is a valid index of `block_phis`.
8. `new_vr` holds the right value at the end of that predecessor (dominance, no redefinition, no lost copy).
9. A non-TEMP `new_vr` (not tracked in use lists) is acceptable as a phi operand.
10. `new_vr` has the phi's width and type.

**Checked by.**
1. `use_def.c: ssa_opt_build_chains` (one record per operand); `rewrite.c:157` re-adds it for a TEMP `new_vr`.
2. `branch.c: ssa_drop_phi_edge` removes one record and renumbers one per shifted operand, in ascending order.
3. `opt_dsl_phi.h: opt_dsl_phi_remove_use` and `sccp.c: sccp_drop_phi_operand_uses` remove one record per operand.
4. `rewrite.c:111-113`: a renamed phi no longer matches, so the next identical record reaches the next phi.
5. `rewrite.c:111` (bounds and vreg test). The record is still copied to `new_vr` (`rewrite.c:157`), an over-approximation.
6. `rewrite.c:133`.
7. The records come from loops over `cfg->num_blocks` (`use_def.c: ssa_opt_build_chains`).
8. Callers only: `cprop.c` (def_total and phi-use refusals), `phi.c: phi_replacement_value_stable`. Not audited for gvn or `opt_dsl_phi.h` trivial phis.
9. Callers: the `cprop.c` paths that pass VAR/PARAM refuse phi uses (`cprop.c:420`); `phi.c: phi_copies` does the same for a non-TEMP root.
10. Callers: `cprop.c` btype tests, `phi.c: phi_scc_replacement_type_valid`. Not audited for the others.

**Tried.**  No condition is NOTHING. Programs in `out/`, none a proof:
- a.c: one value into several phis at one slot: missed (function did not run).
- b.c: constant switch/branch edges with duplicated values: missed.
- c.c: nested loops with copy and congruent phis: same, 6 of 6 lines.
- d.c: dead edges inside loops, redundant loop phis, 64-bit: same, 6 of 6 lines.
- e.c: rotated and redundant loop phis, selects: same, 6 of 6 lines.

**Open.**  Weak on dynamic evidence: it was not confirmed that the programs which ran also shifted slots before renaming.
Conditions 8 and 10 belong to the callers and were only partly read. `dup_diamond.c` and `dead_loop.c` edits to phis were
seen only through their calls to `ssa_drop_phi_edge` and rebuild.

## `ssa_opt_replace_all_uses`

- hash: 6ffa6dd2bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Rewrites every recorded use of TEMP vreg old_vr (instruction operands and phi operand slots) to new_vr, moves the use records to new_vr's list, and returns the count; returns 0 and changes nothing if old_vr is not a TEMP or any use is a fused barrel-shift src2.

**Needs.**
1. The use list of old_vr is complete and exact (every operand position that reads it, no stale entries), so no reader keeps the old vreg.
2. rewrite_operand covers every operand slot that scan_instr_uses records (src1, src2, MLA accum, STORE* dest).
3. A STORE whose dest is a non-lval value def is never rewritten (scan does not record it as a use, rewrite has no such test).
4. A fused barrel-shift src2 keeps its vreg identity.
5. A phi use record (block, slot) still names the slot that holds old_vr (no reorder/removal since recording); rewriting stops at the first matching phi, so two phis with old_vr in one slot need two records.
6. new_vr holds the same value as old_vr at every use (dominance, no redefinition between, same width/extension): caller's job.
7. Tags of the use (is_lval, is_local, type) stay valid for new_vr.
8. new_vr's use list gains each moved use exactly once per record, so a later replace of new_vr is complete.

**Checked by.**
1. NOTHING here (built by use_def.c: ssa_opt_build_chains; later passes maintain it).
2. rewrite.c 60-88 vs use_def.c scan_instr_uses: same set of slots.
3. NOTHING (rewrite.c 81-88 has no is_lval test; harmless only while a def's dest never equals one of its own sources, which SSA gives).
4. rewrite.c 141 (via 91-103; src2 only, shift read from orig_index).
5. NOTHING (rewrite.c 110-114 matches on the old_vr value, which tolerates stale slots only when the value is still there).
6. NOTHING (callers: cprop.c 68/586/712/791 and phi.c; known report cprop-var-stackoff-forwards-narrow-slot-read.md covers the narrow case).
7. NOTHING (cprop.c 710 comment claims it).
8. rewrite.c 153-158.

**Tried.**
1. Copy chains, loops with swapped copies, stores, post-increment stores, MLA shapes, shift operands (a1, a2, a3, b1, b2): same.
3. No program: needs a STORE def that also reads its own dest vreg; not reachable from C as far as I could tell.
5. c1.c (trivial phis, duplicate phis, phi cycles): same, but lines 151 and 157 never ran, so no phi-use program ran.
6. a1-a3, b1, b2: same.
7. a1, a3 (deref and store uses of copies): same.

**Open.**  Weak: the phi branch (151, 157) and the early returns 134, 138 never ran in the 6 programs, so conditions 5 and 1-for-phi are unexercised. Did not read the callers in phi.c or dup_diamond.c beyond the quoted lines. Did not read the earlier card.

## `ssa_opt_has_side_effects`

- hash: 29762a5db2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the op is a hazard other than memory read / flag use (stores, calls, branches, asm, ...), so DCE must keep it; LOAD_POSTINC is excluded.

**Needs.**
1. Every op that writes memory, calls, traps or has another effect carries a hazard bit in ir_op_props.
2. LOAD_POSTINC (updates its pointer) never reaches SSA DCE with a dead dest but live pointer.

**Checked by.**
1. op_props table via IR_HZ_FROM_OP mask (line 18); callers add volatile and lval-dest checks (temp_worklist.c: ssa_opt_dce).
2. regalloc_post.c:1853 creates POSTINC only after SSA runs (grep: no other creator), so the exclusion is unreachable in SSA.

**Tried.**  Ran a loop/phi program (out/t1.c): same. Table contents of ir_op_props not audited per op.

**Open.**  Per-op hazard table completeness.

## `ssa_opt_nop_instr`

- hash: 9298254543
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns instruction idx into NOP after dropping its use entries from the operands' vreg lists.

**Needs.**
1. Every operand scanned by ssa_opt_scan_instr_uses (src1, src2, MLA accum, STORE* dest) is un-recorded here, once per occurrence.
2. Use entries are recorded per operand occurrence, so single removal per operand matches.
3. Other 4th-operand ops are not tracked by SSA at all.

**Checked by.**
1. Lines 29-49 mirror use_def.c ssa_opt_scan_instr_uses exactly, including STORE dest (no is_lval check, but a missing entry is just not found).
2. use_def.c: ssa_opt_add_use_instr appends per operand; remove loop removes one entry.
3. Scan ignores them too (consistent); such ops are created after SSA.

**Tried.**  out/t1.c: same (lines 27, 40-48 not reached). A non-lval STORE value-def with a dest vreg that equals a use elsewhere could drop another use of the same instr idx; not constructed.

**Open.**  Non-lval STORE dest: removal at 46 may erase a real use entry of the same vreg in this instr (x = ...; then STORE value-def writing its own vreg as src?); unlikely.

## `ssa_opt_rewrite_operand`

- hash: e8e003544e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces vreg old_vr by new_vr in src1, src2, MLA accum and STORE* dest of one instruction.

**Needs.**
1. Covers the same operand slots the use scan records.
2. Only vreg id changes; flags (lval, type, size) of the operand stay valid for new_vr.
3. Non-lval STORE dest (a def) is not rewritten.

**Checked by.**
1. Lines 60-88 mirror the scan.
2. Caller ssa_opt_replace_all_uses (same file) is used for same-typed copies/phis; not checked here: NOTHING beyond caller.
3. Match on old_vr: a def of old_vr in a non-lval STORE would be rewritten at 84 (NOTHING), but replace_all_uses requires single-def SSA temps, whose def is not among its uses.

**Tried.**  out/t1.c: same (STORE/MLA lines not reached).

**Open.**  Operand-flag compatibility is the callers' job.

## `ssa_opt_use_is_barrel_shift_src2`

- hash: f26e3dfd83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the use is an instruction whose src2 is old_vr and that has a barrel shift fused on it.

**Needs.**
1. Barrel-shift table is indexed by the same orig_index and is final when asked.
2. Only src2 can carry the shift.

**Checked by.**
1. tcc_ir_barrel_shift_at bounds-checks orig_index (tccir_operand.c:1299); table fill order vs. SSA not audited: NOTHING.
2. Line 99-102 assumes it; fusion in opt/flat/fusion/barrel_shift.c places shifts on src2.

**Tried.**  out/t1.c ran 6 of 8 lines: same. No program with a fused shift reaching SSA built.

**Open.**  Whether barrel_shifts is populated before SSA phi passes (else the predicate is always 0).

## `ssa_opt_can_replace_all_uses`

- hash: abe234d3ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  False if vreg has no info or any instruction use is a barrel-shifted src2, so a replacement by a non-register operand would break it.

**Needs.**
1. Every use kind that cannot take the new value is listed (barrel src2 only).
2. PHI uses are fine to rewrite.

**Checked by.**
1. Loop 124-127; other restrictions are on the callers (phi.c: phi_dest_is_sole_def etc.).
2. ssa_opt_rewrite_phi_operand handles phi uses.

**Tried.**  out/t1.c: same (lines 122, 126 not reached).

**Open.**  Callers replacing with a constant or lval operand are not constrained here.
