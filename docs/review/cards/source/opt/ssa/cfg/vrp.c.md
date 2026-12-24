# source/opt/ssa/cfg/vrp.c

## `sv_ind_def`

- hash: ee66606ca0
- status: ok
- report: none
- by: Claude Opus 5.5, 2026-12-02
- reviewed: Claude Opus 5.5, 2026-12-02, after the fix 8757238550
- kind: fact

**Says.**  The loop's next value meets `bound` in direction `dir` when the phi does.

**Needs.**

1. The bound handed down is equivalent or stronger, in unbounded integers.
2. It fits int64 after every step down.
3. The hypothesis is used only on the phi itself, of the previous trip.
4. The relation the SUB case asks for holds in every trip, not only in this one.

**Checked by.**

1. Z3, `tests/formal/vrp_rules.py`, "induction".
2. `sv_ind_vr` (3255), the only caller: a bound outside int32 is false, so every step starts from one that fits.
   `sv_read_const32` gives a signed 32-bit constant. The largest step is ADD, then a fused SAR #31: |bound - c| < 2^32,
   times 2^31, still inside int64 (extremes computed for ADD, SUB, SAR and DIV). Test: `bug_vrp_induction_bound_overflow`.
3. `sv_ind_vr` (3265-3267): a hypothesis answers only for its own vreg and direction.
4. `sv_rel_at`: edges on the dominator path only, no scoped state; the compare runs again after each new definition of its
   operands.

## `sv_commit_jumpif`

- hash: 164dea82a4
- status: draft
- report: none
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03
- kind: rewrites

**Says.**  Turns a CMP+JUMPIF with a decided verdict into an unconditional JUMP (1) or two NOPs (0), and removes the
phi operands that came from the jump's block along the edge that can no longer be taken.

**Needs.**
1. The verdict is right for the CMP/TEST_ZERO at cmp_idx under the JUMPIF's condition (caller's job).
2. No other instruction reads the flags of that CMP (a second JUMPIF, SETIF, SELECT), because the CMP is NOPed.
3. cmp_idx is the compare belonging to jmp_idx (nothing in between that matters).
4. Verdict 1: the fall-through edge is dead, so its phi operands go; but if fall-through and target are the same block
   the edge is still live and its operands must stay.
5. Verdict 0: the target edge is dead, so its phi operands go; same exception.
6. The JUMP keeps the old target.
7. Edges are computed before the instructions are rewritten.
8. jmp_idx is inside the CFG's instr_to_block.
9. The dropped operands' use records are fixed up (the CMP operands' uses are the callers' job).
10. An edge through a block emptied since the CFG was built is not mistaken for the direct one.

**Checked by.**
1. sv_cmp_verdict and the callers sv_try_fold_jumpif / _regreg / _iv_bound / _below.
2. 2705 (sv_try_fold_jumpif), 3704 (iv_bound), 4458 (below) call sv_next_reads_flags; sv_try_fold_regreg (2724-2792): **NOTHING**.
3. sv_visit 4570-4575: only NOPs between i and j, both in one block.
4. 2567 (ft_block != target_block).
5. Not here: 2573 tests only target_block >= 0. Kept by the pass order: `ssa_fold_converging_jumpif` (branch.c:1919-1944) drops every
   JUMPIF both of whose edges lead to the same block, and driver.c runs ssa:branch before ssa:vrp in every list. Both phi operands
   come from the same predecessor there, and line 1939 compares the first one with itself, so it always fires.
6. 2557 and 2566.
7. 2559 runs before 2562.
8. sv_visit: i and j lie below bb->end_idx of a CFG block.
9. ssa_drop_phi_edge, branch.c:51-99.
10. sv_jumpif_edges skips NOPs, so the fall-through can name the block M behind an empty block E. Verdict 0 with target M drops (src, M) and
    keeps (E, M): right, control now goes through E. Verdict 1 with target M drops nothing: the operand from the dead E is superfluous, not wrong.

**Tried.**
- 5, reached: an empty counted loop is removed by ssa:loop_const_sim at -O2 after the last jump-to-next cleanup, and the CFG has a block that is its
  own neighbour twice (`PHI [B1: T4, B4: T5, B4: undef]`): out/s2_empty_body.c, out/s2_empty_body2.c, out/s2_ec5.c, out/s2_ec7.c: "same", ssa:branch removes the jump first.
- 5, the same two with `TCC_DISABLE_PASS=ssa:branch`: **hit** (want `103 5 1`, got `5 5 1`; IR interpreter: wrong after ssa:vrp). The missing guard is real and hidden.
- 5, verdicts only vrp finds (64-bit, joins, min, `%` against `/`, chains): out/s2_eb1.c to s2_eb4.c, out/s2_ec1.c to s2_ec8.c: same or missed, for the same reason.
- 2: out/s2_swap1.c (compares of one pair in both orders, all 18 lines ran): same. A sweep of the IR of 1685 c-torture files at -O2 (after ssa_phi,
  ssa:branch, ssa:cmp_eq_prop) found no JUMPIF that follows another JUMPIF without a compare between them.
- 4, 5 with non-empty bodies (first reading, about 40 programs): same.

**Open.**  Item 5 is ruled out by branch.c:1919-1944 as long as ssa:branch runs before ssa:vrp; the guard `target_block != ft_block` at line 2573 (its twin
branch.c:257 has it; cmp_eq.c:301 has not and relies on the same order) costs nothing and should be added. cmp_eq_prop and switch_fold run between the two passes; they only make JUMPs and
NOPs, no new JUMPIF. Item 2 for regreg: no shape known, not proven impossible.

## `sv_def_past_copies`

- hash: cdda513d33
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Follows plain copies `T <- T` from `*vr` and returns the index of the instruction that defines the value, or -1; on the way it overwrites `*vr` with the source vreg it followed.

**Needs.**
1. Every vreg on the chain is a TEMP with one definition, so each copy is one SSA name.
2. A copy it follows is a plain 32-bit register copy: an ASSIGN from a non-lval, non-local, non-llocal vreg of btype INT32.
3. The copy keeps the value: the ASSIGN's destination is as wide as its source.
4. The chain is short and acyclic.
5. When it gives up it must not leave `*vr` naming a value that is not the one asked about: it rewrites `*vr` to the source vreg even when that source is a PARAM or a VAR and it then returns -1.

**Checked by.**
1. 3845 (TEMP), 3848 (`def_instr >= 0`, `ssa_opt_def_total == 1`).
2. 3852-3853.
3. NOTHING.  tcc narrows with an explicit `UBFX` (out/p12.ir: `T17 <-- T6 UBFX #256`), so no narrowing ASSIGN was seen; the test itself is not there.
4. 3843 (`k < SV_PROVE_DEPTH`), 3860.
5. NOTHING.  `sv_same_def` (vrp.c:3566-3569) compares the two rewritten vregs and answers 1 when they are equal, so two TEMPs copied from the same PARAM or VAR at different times are one value to it.  The other callers test the returned index and are not affected.

**Tried.**  p12, p13 (unsigned char and unsigned short counters, judged "same"): the chain stops at the UBFX.  p20, p21 (two reads of one PARAM / one VAR around a write, "missed": no function of the group ran, an earlier pass had already forwarded both reads).  p37, p38 (the same with the address taken, "same"): out/p37.ir shows both reads forwarded to `CMP T0,P0` before ssa:vrp, so no copy from the slot was left.

**Open.**  Whether a read of a PARAM or VAR ever survives as `T <- P` / `T <- V` around a write to that slot until ssa:vrp.  Both shapes are in the dumps (`T7 <-- P0 [ASSIGN]`, `T0 <-- V1 [ASSIGN]`), but not with a write between the two copies.

## `sv_nonzero`

- hash: a229528fd5
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when v is known to be non-zero: its range excludes 0, a non-zero fact is in scope for its slot, or, past copies, it is a decreasing loop's variable that is at least 1 in every trip.

**Needs.**
1. Under any_trip (a proof about every trip) no fact in scope may be used: only a constant's own range.
2. The range and the nz flag are those of the value at the point asked about, not of an earlier trip's value.
3. The loop's variable is at least 1 in every trip: every edge into the header brings a positive value, so `x - 1` never wraps.
4. For the chain part v is a register read of a TEMP, and the chain is bounded.

**Checked by.**
1. 3872.
2. 3874 and 3877 read `s->ranges` through sv_operand_range / sv_operand_slot, which are dominator-scoped; 3872 keeps them out under any_trip.
3. sv_dec_iv_ge1 (4003-4004).
4. 3881.

**Tried.**  p4, p9, p11, p14, p15, p22 (9-11 of 12 lines), p6: "same".  Lines 3875, 3878 and 3882 never ran in any program judged.

**Open.**  3875 and 3878 (a range or an nz flag answering without the chain) were not reached; the nz flag is set outside this group.

## `sv_edge_positive`

- hash: 19eeea6b13
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the edge pred -> block is taken only with v non-zero: by the compare that ends pred, or by a compare on the single-predecessor edge into a block on pred's dominator chain, or because v is known non-zero.

**Needs.**
1. The compare read for an edge is the one that decides it: pred's last real instruction before its JUMPIF, a plain word compare, not volatile, no barrel shift, and block is one of the JUMPIF's two edges.
2. The value compared is the value of v at the edge asked about.
3. `v >u 0`, `v != 0` and `v >s 0` all give what the callers need (v non-zero).
4. Every way into pred passes the edge the walk steps to: it steps only to a block with exactly one predecessor, or up the idom chain to one.
5. v means the same value at the ancestor's edge as at the asked edge.
6. The walk is bounded.

**Checked by.**
1. sv_edge_cmp_v (vrp.c:3658-3687) with sv_jumpif_edges (555-564).
2. 3677-3685 (sv_same_value).
3. 3901.
4. 3905, 3910-3914, 3917.
5. NOTHING in this function; sv_same_value_d / sv_same_def (3598-3617, 3559-3595) need two single-def TEMPs and refuse a phi, so a loop-carried name cannot be matched with a name of another trip.
6. 3896, 3910.

**Tried.**  p4, p9, p22 (17 of 17 lines), p11, p14, p15 (16 of 17): "same".

**Open.**  Nothing.

## `sv_back_edge_positive`

- hash: 5342913f0a
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  sv_edge_positive for a loop's back edge, with any_trip raised around the call so that no fact about this trip is used.

**Needs.**
1. any_trip is raised for the whole call and restored on every path.
2. Its answer is used only where "in every trip" is what is meant.

**Checked by.**
1. 3926-3928 (one call, nothing in between).
2. The two callers: sv_dec_iv_ge1 (4003) and sv_dec_iv (4014) both ask about the back edge of the loop being proved.

**Tried.**  p1, p4, p8, p12-p16, p22-p25, p31-p36, v1 (5 of 5 lines): "same".

**Open.**  Nothing.

## `sv_is_dec`

- hash: 580370a5aa
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 and *w when v, past copies, is defined by `w - 1` or `w + (-1)`, w a plain 32-bit register.

**Needs.**
1. v is a register read of a single-def TEMP (past copies).
2. The defining instruction is an ADD or a SUB with no barrel shift.
3. Its second operand is a plain 32-bit immediate: 1 for SUB, -1 for ADD.
4. Its first operand is a non-lval vreg of btype INT32.
5. The ADD/SUB's destination is 32-bit too, so the subtraction does not wrap at a narrower width.

**Checked by.**
1. 3937 and sv_def_past_copies.
2. 3943.
3. 3948-3949.
4. 3949-3950.
5. NOTHING.

**Tried.**  p12, p13 (byte and short counters, "same"): out/p12.ir shows the back operand as `T8 <-- T17 [ASSIGN]` with `T17 <-- T6 UBFX #256`, so 3943 refuses it.  p16, p23 (15 of 16 lines): "same".

**Open.**  Nothing.

## `sv_dec_phi`

- hash: 93bc5cf705
- status: draft
- report: cfg-entry-loop-header-misses-phi.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Recognises x as the header phi of a decreasing loop of two edges: one operand from a block the header dominates (the back edge, `x - 1` past copies) and one from outside (the entry), and fills the header, both predecessor blocks, the entry operand and the back operand.

**Needs.**
1. x is a TEMP with one definition, and that definition is a phi of its block.
2. The phi has exactly two operands and their predecessor blocks are in range.
3. Exactly one operand comes from a block the header dominates, so the other is the only entry.
4. The header has no other way in: no third predecessor, and no entry the predecessor list does not hold (a label whose address is taken, an asm goto target, a switch-table entry).
5. The back operand is `x - 1` past copies, of x itself.
6. The phi and its operands are 32-bit values (the operands are rebuilt as INT32 without looking at the phi's own btype).

**Checked by.**
1. 3963-3967.
2. 3967, 3973-3974.
3. 3975-3981.
4. NOTHING: the header's predecessor count is not compared with the phi's, and an operand's pred_block is not checked to be a predecessor of it.  sv_edge_positive re-checks that each named block really jumps to the header (sv_jumpif_edges), which covers the two edges it is given.
5. 3983-3988.
6. sv_is_dec 3949-3950 asks for an INT32 first operand.

**Tried.**  p2, p3 (asm goto and computed goto into the header), p19, p32, p33 (goto and switch-table entry into the body past the compare), p34, p35 (asm goto and computed goto into the body; the counter starts at a constant, so the fold does fire in that shape): all "same".  In each the header's phi got a third operand or the counter stayed in memory with no phi, and 3968 or 3981 refused.  p12, p13 (narrow counters): 3968 refused.

**Open.**  A header with two phi operands and an entry the predecessor list does not hold.  The report on this card shows such a list exists for the entry block; a loop header in block 0 then gets no phi at all, which 3963 refuses.

## `sv_dec_iv_ge1`

- hash: c9c37bb1e5
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 and *init when x is a decreasing loop's variable whose every edge into the header is taken with a positive value: the back edge with `x - 1`, the entry edge with the entry value.

**Needs.**
1. x is such a phi (sv_dec_phi).
2. The back edge is taken only with the value it brings (`x - 1`) above 0.
3. The entry edge is taken only with the entry value above 0.
4. So x is at least 1 in every trip and `x - 1` never wraps.

**Checked by.**  1. 4000.  2. 4003.  3. 4004.  4. follows from 2 and 3.

**Tried.**  p4, p14, p15, p22 (6 of 6 lines): "same".

**Open.**  The comment's "x <=u init" is not used by any caller (sv_nonzero takes only the non-zero answer), so it was not tested.

## `sv_dec_iv`

- hash: 75dac389ae
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 and *d when x is a decreasing loop's variable that is at most its start: the back edge is taken only with the x it decrements, or sv_dec_iv_ge1 holds.

**Needs.**
1. x is such a phi (sv_dec_phi).
2. Either the back edge is positive for x itself, or sv_dec_iv_ge1 holds.
3. So x is at most the entry value in every trip, which is what sv_prove_below (4173-4179) uses to prove `x < y` from the entry value.

**Checked by.**  1. 4013.  2. 4014-4015.  3. follows from 2 and sv_dec_phi 5.

**Tried.**  p1, p4, p8, p16, p22-p25, p31, p33-p36, v1 (4 of 4 lines): "same".  The fold it feeds does fire: out/v1_constinit.ir has the compare gone after ssa:vrp and out/p36.ir the whole loop; both print the right value.

**Open.**  Nothing.

## `sv_load_var_writes`

- hash: 531e45b90d
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  For the LOAD at def, the list of every write of the VAR it reads (-1 ends it), or NULL when they are not all known.

**Needs.**
1. def is a LOAD and the access is not volatile.
2. Its source is an lval, local, non-llocal read of a VAR vreg at INT32 width.
3. The VAR's position is in range and its list is known (not -2).
4. The list is every write of that VAR.

**Checked by.**
1. 4024.
2. 4028-4029.
3. 4032.
4. The fused scan in ssa_opt_vrp (vrp.c:4695-4739) puts -2 for an addressed or volatile VAR, for more than SV_VAR_WRITES writes, and for any write that is not an INT32 STORE/ASSIGN into a local slot.

**Tried.**  p8, p17, p18, p27, p28, p36 (12 of 14 lines): "same"; in p36 the list is used and the folded loop prints the right value.

**Open.**  A write that is neither a dest-vreg write nor an address-taking LEA (an inline-asm operand naming the slot); no program built.

## `sv_write_value`

- hash: 7f2ac13cae
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The value the write at w stores: the first operand of the instruction, with a vreg source's btype set to INT32.

**Needs.**
1. The first operand of a STORE/ASSIGN is the stored value.
2. Setting INT32 is right: the source is a 32-bit value, or one whose 32-bit view is what an INT32 slot keeps.
3. The source is not an lval (the caller refuses those).

**Checked by.**
1. The caller passes only writes from the list of STORE/ASSIGN (vrp.c:4707).
2. NOTHING here; sv_prove_below asks sv_operand_range for the slot's 32-bit range, which a 64-bit source does not have.
3. vrp.c:4198.

**Tried.**  p8, p17, p18, p27 (a long long stored into the int slot), p28, p36 (5 of 5 lines): "same"; in p27 the fold did not fire.

**Open.**  Nothing.

## `sv_pos_dominates`

- hash: 8ae44b07bb
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether block a's end (or instruction at_a in it) is always passed before instruction at_b of block b: in the same block at_a < at_b, otherwise block dominance.

**Needs.**  none beyond the types.

**Open.**  Nothing.  Its callers pass at_a = -1 only for a phi, and -1 < at_b is then right.

## `sv_block_has_write`

- hash: 38f731e6d0
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether one of the writes in vw lies in block b.

**Needs.**  none beyond the types (vw is a -1-ended list).

**Open.**  Nothing.  4 of 5 lines ran (p8, p17, p18, p27, p28).

## `sv_in_list`

- hash: fb66e269e1
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether b is among the first n entries of list.

**Needs.**  none beyond the types.

**Open.**  It never ran in any program judged: no plain-C program reached a memory VAR whose writes and its LOAD sit in blocks that neither dominates the other (see sv_write_is_current).

## `sv_write_is_current`

- hash: 13c46ec9ac
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether a proof about what the write w stored may use the names w used as they are at the compare that reads the LOAD at l.

**Needs.**
1. No name w used is defined again between the write the LOAD read and the compare.
2. A name w can see (its definition dominates w) is not defined again on a way w -> compare that passes no other write of the VAR.
3. No step of the proof chain lies before w.
4. The write is not after the LOAD, and a stored value inside another stored value's proof takes only the plain case.
5. Where w may reach the LOAD through a block that has no write, that block does not dominate w.

**Checked by.**
1. NOTHING here: the function never looks at the stored operand's names.  The caller leaves it to others: sv_prove_below refuses a VAR value while `stored` (4161), sv_slot refuses a written PARAM and a multi-def TEMP (191-221), sv_def_past_copies refuses a multi-def TEMP (3848).  So only names that cannot change reach the recursion.
2. The anchors (4084-4086) and the walk back from the LOAD (4099-4111).
3. 4084-4086.
4. 4087-4088, 4089-4090, 4092-4093.
5. 4114-4132.

**Tried.**  p8, p17, p18, p27, p28, p36 (inlined return slots with one and two writes, nested slots, a wide store): "same", 21 of 39 lines.  Lines 4093, 4097, 4107-4109 and 4119-4129 never ran.

**Open.**  The function is about names that can be redefined, and every such name is refused before the recursion, so its answer only matters for names that are immutable anyway.  The one way in would be a multi-def TEMP at ssa:vrp time; no program produced one.

## `sv_private_var_write`

- hash: fd948cfbf2
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether the instruction is a write into a VAR whose address is never taken, so that no pointer reaches it.

**Needs.**
1. It is a STORE or an ASSIGN.
2. Its destination is a VAR vreg, not an llocal, and an lval destination is a local one.
3. That VAR's address is never taken.
4. The write cannot be seen another way: a volatile VAR, a slot a nested function shares, an asm operand.

**Checked by.**
1. 4238.
2. 4242-4243.
3. 4246, from the LEA scan of ssa_opt_vrp (4682-4694).
4. NOTHING; var_addr does not look at is_volatile.

**Tried.**  p7 (a local written between a strnlen call and the byte load): "same", 4 of 11 lines, it refused at 4239 because the write had been promoted away.  p26 (an inlined return slot in the same place): "same", the function did not run.

**Open.**  Whether a member of an addressed struct or array ever has a VAR vreg of its own (a direct store to it would then look private although a pointer reaches it); no program built.

## `sv_ind_vr`

- hash: b46eee9c22
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when every value `vr` takes in the loop at `in->header` is `>= bound` (dir > 0) or `<= bound` (dir < 0): by the range in scope for a value defined outside the loop, by a hypothesis over the phis of the loop, or by the per-op rules on its defining instruction.

**Needs.**
1. A bound outside the int32 domain is answered before anything else, and only in the direction that is trivially true or trivially false.
2. The range read for a value whose definition the header does not dominate must be a fact about that value for the whole loop.
3. A hypothesis recorded for a phi dest may justify only that dest's value in this loop, and only a claim no stronger than the hypothesis.
4. A phi recursed into is an int32 phi whose operands are single values.
5. `sv_midpoint`'s claim (x <= vr <= y, no wrap) holds where the span or the sum is computed.
6. `sv_ind_def`'s rules for each op are sound.
7. The budget and the depth only lose proofs.

**Checked by.**
1. 3251-3252, 3255-3256.
2. 3259-3263; `vrp.c: sv_slot` (191-221: a single-def TEMP, an unwritten PARAM, a VAR with one store).
3. 3265-3267 (a weaker hypothesis justifies the claim), 3276-3281 (pushed before the operands, popped after).
4. 3271-3280.
5. `vrp.c: sv_midpoint` (1644-1727: `s->wrapv`, `sv_nsw`, the relation at the def block).
6. `vrp.c: sv_ind_def` (3174-3244).
7. 3257, 3274.

**Tried.**  `p5_ctl_iv_bound`, `p6_ctl_dec_below` (16 and 25 of 33 lines), `p11_two_back_edges`, `p13_two_entries`: the induction over one back edge carrying a merge of `i` and `i + 1`, and over two entry edges, stayed undecided; no difference at any level. `p12_back_edge_const` (a back edge that brings a constant below the entry value) was rejected as invalid: the program overflows, so it proves nothing.

**Open.**  3263 reads the range in scope at the header for a value defined outside the loop; that is sound only because such a value has one definition (`sv_slot`). A TEMP with both a phi and an instruction definition (the regalloc fallback `sv_slot` does not exclude) would let a loop-varying value take this path; I found no program that produces that shape.

## `sv_op_reads`

- hash: 5fd666f467
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when the compare operand `x` reads the value `v`: the same tracking slot, or the slot `v` copies through one ASSIGN/LOAD.

**Needs.**
1. Two operands naming one slot read one value.
2. The one hop is a copy: `v`'s def is an ASSIGN, or a LOAD that moves a slot rather than reading through a pointer.
3. A "no" only loses a bound.

**Checked by.**
1. `vrp.c: sv_slot` (191-221), `vrp.c: sv_operand_slot` (226-236: an `is_lval` operand counts only as a direct VAR-slot read).
2. 3369-3370, 3373-3375; `vrp.c: sv_classify_operand` (372-375); `vrp.c: sv_operand_slot` (233-235: a deref through a register is not a slot).
3. 3370, 3372, 3375.

**Tried.**  `q3_deref`, `q4_struct`, `q5_struct2`, `q6_structcopy` (IR dumps): a deref through a register prints as `T <- P0***DEREF***` and is refused, struct fields are promoted or forwarded to the source pointer, so no field or deref operand shared a slot with a compare operand. `p1`..`p13`.

**Open.**  `sv_operand_slot` cannot tell a deref whose base is a direct stack location naming a VAR (`T <- V***DEREF***`) from a direct read of that VAR, and it ignores the offset, so two fields of one struct would share a slot. Both need a VAR that stays in memory: one whose address is taken has no slot, one that is not addressed is promoted. No program I wrote produces the shape.

## `sv_edge_bound`

- hash: 6ec68c7dc3
- status: draft
- report: vrp-mul-in-64bit-expansion-becomes-zero.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Narrows `[*lo,*hi]`, the range of `v`, by what the compare closing the edge `pred->c` says about `v`.

**Needs.**
1. The edge `pred->c` is taken only under that compare, and `c` is exactly one of the compare's two edges.
2. `ao` reads `v`, after the swap when only `bo` does, and the token is an order.
3. The interval is right for the token: an immediate through `sv_interval_for`, a register through its range and the order rules.
4. The other operand's range is the same at `pred` as at `c`.
5. The meet never widens.

**Checked by.**
1. `vrp.c: sv_edge_cmp` (1343-1359).
2. 3384-3394.
3. 3395-3399 (`sv_interval_for`, 148-162), 3400-3414.
4. NOTHING: it rests on the scoped state at `c` holding at `pred`, which holds only because `sv_seed_phis` runs before `c`'s own instructions (`vrp.c: sv_visit` 4568) and every dominator of `c` dominates `pred`.
5. 3417-3418.

**Tried.**  `p10_edge_bound_boundary` (the edge `x < 10` bounds the phi by 9: `z >= 10` folds, `z >= 9` does not), `p9_phi_rel_boundary`, `p13_two_entries`; all "same".

**Open.**  The register case (3400) takes the other operand's range from `sv_operand_range`, which the open report names as the place to start for a wrong range on a MUL; nothing in this function re-checks it.

## `sv_range_on_edge`

- hash: 37257eae4d
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 and the range of `v` on the edge `pred->block`, or 0 when nothing bounds it or the edge is infeasible.

**Needs.**
1. The scoped state it reads is `block`'s dominator path only.
2. A block on `pred`'s dominator chain with one predecessor has no second way in.
3. The walk stops at the first block that dominates `block`, so no fact from above the loop reaches a value of this trip.
4. A full range means "nothing".

**Checked by.**
1. `vrp.c: sv_visit` (4568).
2. 3440 — NOTHING for a hidden entry (a computed goto, an `asm goto` target, a switch table entry).
3. 3434, 3438-3439.
4. 3445-3446.

**Tried.**  `p1_goto_edge_range`, `p2_goto_loop_phi_rel`, `p3_goto_iv_bound`, `p4_goto_dec_below` (a computed goto into the guarded block, into a loop body and into a decreasing loop): tcc leaves the variables unpromoted (`V1 <-- V1 ADD #1`, `IJMP GlobalSym`), no phi exists and none of the edge functions ran ("missed", or 6 of 30 lines of `sv_edge_cmp_v` in `p4`).

**Open.**  Hidden entries are not counted by 3440. The four programs show that a computed goto also stops SSA promotion, so the missing condition has no effect there; an `asm goto` target or a switch table entry that keeps promotion was not tried.

## `sv_seed_phi_rel`

- hash: ea55f70bcc
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  When every incoming edge of a phi compares the operand it brings against one value `w` live into the block, bounds the phi's dest by `w`'s range.

**Needs.**
1. The phi is an int32 phi with one def and at least two predecessors.
2. `w` is one value on every edge into the block and at the block, and its range is known there.
3. The relation on every edge, with its strictness, gives the bound.
4. An empty meet is dropped, never widened.

**Checked by.**
1. 3458-3459.
2. 3473-3477; `vrp.c: sv_rel_merge` (1441-1466, every predecessor).
3. 3478-3501; `vrp.c: vrp_cmp_implies`.
4. `vrp.c: sv_set_intersect` (505-514).

**Tried.**  `p9_phi_rel_boundary` (`i < w` with `w <= 100` on both edges: `i > 99` folds, `i >= 99` stays), `p2_goto_loop_phi_rel` (computed goto, no phi), `p13_two_entries`: all "same".

**Open.**  The candidate `w` is read only from the first edge (3460-3472); `sv_rel_merge` re-reads every edge, which I read but did not attack with a first edge whose `w` differs from the others in a way `sv_rel_match` accepts.

## `sv_seed_phis`

- hash: 53cf771192
- status: draft
- report: cfg-entry-loop-header-misses-phi.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Gives every phi of the block its range: a loop phi by induction, any other phi the hull of its operands' ranges on their edges, then the relation of `sv_seed_phi_rel`.

**Needs.**
1. A phi with one operand is not "equal to its operand" when the variable can also be read on an entry the phi has no operand for.
2. The hull covers every operand, and each operand's range is the range it has on its own edge.
3. A loop phi's back-edge operand carries the previous trip's value, so its scoped range must not be used.
4. A dest that already has a range is left alone.

**Checked by.**
1. NOTHING: that is the open report.
2. 3520-3545; `vrp.c: sv_phi_operand_range` (623-633), `vrp.c: sv_range_on_edge`.
3. `vrp.c: sv_phi_is_loop_phi` (331-344).
4. 3512.

**Tried.**  `p10_edge_bound_boundary`, `p13_two_entries`, `p9_phi_rel_boundary` (hull and record/query meet boundaries); `p5`, `p6` (23 of 29 lines): all "same".

**Open.**  3534 keeps the edge record when the record and the edge query disagree; I did not find a program where they disagree in a way that matters.

## `sv_same_def`

- hash: b270ba6580
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when two TEMPs are each defined once by the same pure operation on operands with the same values.

**Needs.**
1. Both are single-def TEMPs, followed through plain int32 register copies only.
2. The same op, from the pure set, with no fused barrel shift.
3. The two results have the same width and signedness.
4. The source operands have the same values, at the same width.

**Checked by.**
1. 3562-3571, 3573-3574; `vrp.c: sv_def_past_copies` (3840-3862).
2. 3576-3585.
3. 3586-3588.
4. 3590-3595 — NOTHING for the width or the signedness of the sources.

**Tried.**  `q1_narrow` (IR dump): tcc narrows with `SBFX`/`UBFX` into a new TEMP, so an arithmetic source is never one vreg read at two widths; `p6_ctl_dec_below` (12 of 30 lines): "same".

**Open.**  A source read at two widths, or one vreg read as 64-bit and as 32-bit, would be taken for one value. `sv_same_operand` (2715-2721) compares the vreg and the addressing flags only, so 3590 and 3595 cannot see it; I found no C that makes tcc emit that shape.

## `sv_same_value_d`

- hash: a25bdfcbd8
- status: draft
- report: vrp-mul-in-64bit-expansion-becomes-zero.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when two operands hold one value: the same operand, one constant, or one computation.

**Needs.**
1. `sv_same_operand`'s "same vreg and addressing flags" means the same value, whatever the width.
2. Two equal singleton ranges are a fact at the point of the question, and not a fact about an earlier trip.
3. A 64-bit operand is the same register or the same constant, not the low half of the register.

**Checked by.**
1. 3608, 3610 — NOTHING: `vrp.c: sv_same_operand` (2715-2721) compares neither `btype` nor `is_unsigned`.
2. 3613 (switched off under `any_trip` unless both are immediates).
3. 3603-3608 — the same gap as 1.

**Tried.**  `q1_narrow` (no two-width read of one vreg in the IR), `p3`, `p4`, `p6` (5, 5 and 8 of 12 lines): "same".

**Open.**  The callers that could pass two widths of one vreg are `sv_clean_path` (`y` int32 against strnlen's `size_t m`, 4442) and `sv_strnlen_of` (4310); `sv_edge_cmp_v` and `sv_prove_below` pass int32 on both sides. The strnlen path was not tried. 3613 also takes the ranges from `sv_operand_range`, which the open report names.

## `sv_same_value`

- hash: ea475a4906
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  `sv_same_value_d` at depth 0.

**Needs.**  none beyond the types.

**Checked by.**  3622.

**Tried.**  nothing of its own.

**Open.**  nothing.

## `sv_loop_invariant`

- hash: dea4ab15c1
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when the loop bound `y` is one value through the whole loop at the header: a plain constant, an unwritten PARAM, or a TEMP defined in a block that dominates the header.

**Needs.**
1. A TEMP's one definition lies outside the loop.
2. A PARAM is never written and never addressed.
3. A VAR's store may sit inside the loop, so a VAR is never invariant.
4. An immediate is a plain constant, not a symbol.

**Checked by.**
1. 3639-3646 (`b == header` and `!dominates(b, header)`), `vrp.c: sv_slot` (197-205).
2. `vrp.c: sv_slot` (208-212).
3. 3637-3638.
4. 3631-3632.

**Tried.**  `p7_iv_check_noindex`, `p8_iv_entry_le` (the fold path that calls it): "same". The shared coverage build stopped reporting line counts after its rebuild, so I cannot say which of its lines ran in these two.

**Open.**  Nothing in the function checks that a TEMP with a phi definition and an instruction definition is not redefined in the loop (`sv_slot` counts instruction definitions only).

## `sv_edge_cmp_v`

- hash: efcfcf05b6
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1, `*y` and `*tok` when the edge `pred->block` is taken under a compare that reads as `v TOK y`; 0 otherwise.

**Needs.**
1. `pred`'s last real instruction is a JUMPIF and the one before it a plain, non-volatile CMP with no fused shift, so the JUMPIF reads that compare's flags.
2. `block` is exactly one of the JUMPIF's two edges; the token is the JUMPIF's, negated on the fall-through.
3. Both compare operands are int32.
4. The operand matched against `v` holds `v`'s value.

**Checked by.**
1. 3658-3665.
2. 3666-3673.
3. 3674-3676.
4. 3677-3685; `vrp.c: sv_same_value`.

**Tried.**  `p4_goto_dec_below` (6 of 30 lines), `p6_ctl_dec_below` (23 of 30), `p8_iv_entry_le` (an entry guard `i <= n` against a back edge `i < n`: no fold), `p7_iv_check_noindex`: all "same".

**Open.**  3661 takes the compare as the last real instruction before the JUMPIF; a flag-setting instruction fused into that compare (a `TEST_ZERO` in its place) is refused at 3663, and I did not look for a JUMPIF whose flags come from further up.

## `sv_chain_step`

- hash: c87547b2ea
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The step budget of one proof: it resets the counter at depth 0 and refuses when the depth or the counter is exhausted.

**Needs.**  none beyond the types: a "no" only ends a proof.

**Checked by.**  3834-3836.

**Tried.**  `p4_goto_dec_below`, `p6_ctl_dec_below` (4 of 4 lines): "same".

**Open.**  3834-3835 resets `chain_steps` whenever a proof starts at depth 0, so a proof entered at depth 0 from inside another one would refill the budget; that can only make a proof longer.

## `sv_src2_range`

- hash: f617a531eb
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The range of q's src2 as q really reads it: the slot's range when q carries no fused barrel shift, otherwise the range of the shifted register (sv_shift_range), or 0.

**Needs.**
1. When q carries a barrel-shift annotation, that shift is on src2, and src1 is read unshifted.
2. The annotation is (kind << 5) | amount with kind 1..3 (SHL, SHR, SAR) and amount 0..31.
3. A shifted src2 is a 32-bit register value, not an immediate.
4. The shifted value is 32 bits wide, so a range outside int32 must not be reported.
5. For SHR the range is monotone in the unsigned reading of the int32 domain.

**Checked by.**
1. NOTHING in vrp.c.  `source/opt/flat/fusion/barrel_shift.c: tcc_ir_barrel_shift_fusion` writes src2 = the shift's source register and src1 = the other operand before it sets `ir->barrel_shifts[q->orig_index]`, and every pass that rewrites an annotated instruction refuses it (`source/opt/ssa/scalar/reassoc.c` `and_not(tcc_ir_barrel_shift_at(...))`, `source/opt/ssa/scalar/gvn.c:1025`, `source/opt/ssa/loop/*`).  The callers read src1 unshifted (`vrp.c:2000`).
2. The fusion refuses amount > 31 and amount 0 for anything but SHL; `sv_shift_range` answers 0 for kind 4 (ROR) at `vrp.c:1544`.
3. `vrp.c:1555`.
4. `sv_shift_range` case 1 returns 0 unless the shifted range fits int32 (`vrp.c:1527`).
5. `sv_shift_range` case 2, `vrp.c:1529-1539`: a non-negative range, an all-negative range with amount >= 1, or the [0, 0xFFFFFFFF >> amt] fallback.

**Tried.**  `out/p7_mid_shift.c`, `p9_bias.c`, `p12_shift_range.c`, `p17_span_merge.c`, `p18_span_phi.c`, `p20_narrow_sym.c`, `p26_mixed.c`: 8 or 9 of the 9 counted lines each, every one judged "same".  Line 1556 (an immediate under an annotation) never ran: no pass builds that shape (`source/opt/ssa/scalar/tmp_block_const.c:191` calls it malformed).

**Open.**  Nothing.

## `sv_def_of`

- hash: 41aeaea1f1
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The single instruction that defines `*vr`, plain 32-bit register copies followed; NULL for a phi, an entry value or a value with more than one definition; `*vr` becomes the value the returned instruction defines.

**Needs.**
1. `*vr` has exactly one definition and an instruction to point at.
2. An ASSIGN/LOAD that is followed is a value-preserving copy: 32 bits on both sides, no fused shift, the source a register read rather than a deref, a symbol or an immediate.
3. The value reached through the copies is the value `*vr` holds wherever `*vr` is live.
4. NULL must cost facts, never give one.

**Checked by.**
1. `vrp.c:1573` (`ssa_opt_def_total` counts the phi as well).
2. `vrp.c:1577-1581`: the op, no barrel shift, `sv_value_vr` rejects an lval, a symbol, an immediate and a multi-def value, and both btypes must be INT32.
3. Single assignment; `sv_value_vr` at `vrp.c:1299`.
4. Every caller reads NULL as "no fact": `sv_is_span` `vrp.c:1624`, `sv_strip_bias` `vrp.c:1610`, `sv_sym_le` `vrp.c:1860` and `1885`, `sv_op_value` `vrp.c:1600`.

**Tried.**  `p9_bias.c` and `p26_mixed.c`: 13 of 15 counted lines; `p1_sc.c`-`p4_uh.c`: 9 of 15; all "same".  Lines 1582 (the reject) and 1585 (the 8-copy cap) never ran in 30 programs: no pass leaves a chain that long, and a copy from a non-32-bit source is not produced.

**Open.**  Nothing.

## `sv_word_def`

- hash: 92bc86d871
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether q is a plain 32-bit value-producing def: a register destination, not a symbol, not a volatile access.

**Needs.**  None beyond the types: "no" is only a refusal.  Its "yes" says nothing about signedness, which it leaves to the callers.

**Checked by.**  The signedness is NOT tested here; each caller that needs a signed operation asks `sv_nsw` itself (`sv_is_span` `vrp.c:1627`, `sv_sym_le` `vrp.c:1864` and `1889`, `sv_midpoint` `vrp.c:1711`) or takes the unsigned reading from the token (`sv_sym_le`'s SELECT rule, where signedness does not matter).

**Tried.**  Every program from `p1_sc.c` on: 3 of 3 counted lines, all "same".

**Open.**  Nothing.

## `sv_op_value`

- hash: 5fa1b7e225
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The register operand as the value its copy chain roots in, or -1.

**Needs.**
1. op is a 32-bit operand, because the copies followed are 32-bit ones.
2. The root denotes op's value wherever op is live.
3. Two operands hold the same value exactly when their roots are equal.

**Checked by.**
1. `vrp.c:1598`.
2. `sv_def_of` `vrp.c:1577-1581`.
3. `vrp.c:1583`.  The 8-copy cap can leave two equal values with different roots, which only loses a fact.

**Tried.**  `p5_mid_div2.c` to `p30_clamp.c`: 5 of 5 counted lines in most of them, all "same".

**Open.**  Nothing.

## `sv_strip_bias`

- hash: 11b1857f35
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  `t`, or the inner value when `t` is sdiv_pow2's rounding bias `a + (a >>u 31)` of one value `a` (a 32-bit register def, not volatile).

**Needs.**
1. The def is an ADD with a fused LSR #31 on src2 whose src1 and src2 are the same value.
2. The bias is 0 (a >= 0), or the caller wants the unbiased value for a form it already reads as the truncating half: the function itself never checks a >= 0.

**Checked by.**
1. `vrp.c:1610` (op, `enc == ((2 << 5) | 31)`, `sv_word_def`) and `vrp.c:1612-1613` (both operands root to one value).
2. NOTHING in this function; it is the callers'.  At `vrp.c:1686` the stripped value goes to `sv_is_span`, which requires it to be `y - x` with x <= y and no wrap, hence >= 0 and the bias 0.  At `vrp.c:1704` the stripped value must be `x + y` of an nsw ADD with x <= y, and `sv_midpoint` then takes `floor_div` from `u == u0`, false once a bias was stripped, so it uses the truncating half and no strictness.

**Tried.**  `p9_bias.c`, `p18_span_phi.c`, `p26_mixed.c`: 9 of 9 counted lines, the pattern matched.  `p5_mid_div2.c`, `p7_mid_shift.c`, `p17_span_merge.c`, `p20_narrow_sym.c`: 6 of 9, the DIV was still a DIV so no bias was in the IR.  All "same".

**Open.**  Nothing.

## `sv_is_span`

- hash: 02431627e9
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether `d` is `y - x` with no wrap and x <= y where `d` is computed; `*y` the value of y, `*lt` whether x < y holds there too.

**Needs.**
1. d's single definition is an unshifted 32-bit register SUB that is not volatile.
2. The subtraction cannot wrap, so d is y - x as a number.
3. src2 is the value x (the same copy root).
4. x <= y holds at the block where d is computed.
5. `*y` is a value, and `*lt` only when x < y holds there.
6. The block it reads the relation from is reached by the paths that compute d.

**Checked by.**
1. `vrp.c:1624`.
2. `vrp.c:1627` (`sv_nsw`).
3. `vrp.c:1627` (`sv_op_value(s, s2) != x`).
4. `vrp.c:1631` (`sv_rel_at` from `sv_def_block(s, d)`).
5. `vrp.c:1631-1635`.
6. `vrp.c:1630` takes the block of the SUB itself, and `sv_rel_at` climbs only the dominator chain from there.

**Tried.**  `p5_mid_div2.c`, `p7_mid_shift.c`, `p9_bias.c`, `p17_span_merge.c`, `p20_narrow_sym.c`, `p26_mixed.c`: 12 or 13 of 15 counted lines.  `p18_span_phi.c`: 11 of 15, the relation between two loop phis is not established and it answers 0.  All "same".

**Open.**  `sv_rel_at` and `sv_rel_merge`, which answer 4, are outside this group; `sv_rel_merge` accepts an edge with no deciding compare when both values are constants.

## `sv_sym_le_edge`

- hash: 77a537fdab
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether a <= b + c for the values a and b carry on the edge pred->block: by arithmetic when both are constants, by that edge's own compare when it orders them, otherwise by the general proof at pred.

**Needs.**
1. a and b are values on that edge.
2. Two constants: the comparison is exact.
3. The edge's compare is a signed 32-bit compare of a and b, and c is -1 or >= 0 so that LE (c >= 0) or LT (c == -1) is what is wanted.
4. Falling through to `sv_sym_le` at pred is sound.

**Checked by.**
1. `sv_sym_le_phi` `vrp.c:1775-1777`.
2. `vrp.c:1753-1754`: `sv_value_const` reads the single defining ASSIGN/LOAD of a plain immediate.
3. `vrp.c:1755-1756`: `bt == IROP_BTYPE_INT32` and `sv_rel_match` with LE or LT; an unsigned token is a different value and cannot match a signed want.
4. `sv_sym_le` reads relations from the dominator chain of pred, and pred dominates block.

**Tried.**  `p15_body_phi.c` (5 of 7 counted lines), `p22_select.c` (4 of 7), `p26_mixed.c`: "same".  Line 1754, the two-constant branch, never ran in any of the 30 programs.

**Open.**  The two-constant branch is read but not exercised.

## `sv_sym_le_phi`

- hash: 72469227a9
- status: draft
- report: cfg-entry-loop-header-misses-phi.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether a <= b + c where pv (a or b) is a phi of block h: it holds when it holds for the values a and b carry on every edge into h, under the hypothesis being proved when pv is a loop phi.

**Needs.**
1. pv is an int32 phi with at least one operand, in a real block.
2. Every listed operand is a value, and both a and b are available on every one of those edges, so the other value is loop-invariant or a phi of the same block.
3. The hypothesis may be used on the back edges only; the entry edges must be proved.
4. The operand list must name every way into h.

**Checked by.**
1. `vrp.c:1770`.
2. `vrp.c:1772-1779`.
3. `vrp.c:1780-1786` and `1793-1794` push and pop; the hypothesis in `sv_sym_le` `vrp.c:1853-1855` answers only for the pair it was pushed for, and a value reaching the phi from outside the loop cannot be that pair.  `p15_body_phi.c` f (j grows by 1, i by 2) is proved, g (j by 2, i by 1) is not.
4. NOTHING.  The loop at `vrp.c:1772` and `1788` runs over `phi->operands` only.  Today no phi has an implicit entry: `docs/bugs/cfg-entry-loop-header-misses-phi.md` reports that a loop header in the entry block gets no phi at all.

**Tried.**  `p15_body_phi.c`: 23 of 25 counted lines.  `p18_span_phi.c` and `p26_mixed.c`: 12 of 25, the availability check refuses.  `p22_select.c`: 19 of 25.  All "same".  Lines 1771, 1778 and 1784 (the 8-hypothesis cap) did not run.

**Open.**  Condition 4 becomes live exactly when the open report is fixed the way it suggests, by giving block 0 a phi whose operand list names its real predecessors only.

## `sv_sym_le_via`

- hash: 53795c38d0
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether a <= b + c at `block` because a compare on the dominator path gives a <= w (or a < w) and w <= b + c follows.

**Needs.**
1. The compare read is the one that decides the edge into a block on block's dominator chain.
2. a is a register operand of that compare, w is the other operand and a value, and w is neither a nor b.
3. The token is signed and gives a <= w, a < w or a == w on that edge.
4. The strict case needs one unit of slack: a < w means a <= w - 1.

**Checked by.**
1. `vrp.c:1809-1811`: one predecessor, that predecessor is the idom and is not the block itself, and `sv_edge_cmp` reads the compare that closes it.
2. `vrp.c:1811` and `1813-1821`.
3. `vrp.c:1822`: LT, LE or EQ after the swap; the unsigned tokens are other values and cannot pass.
4. `vrp.c:1825` (`c + (t == VRP_TOK_LT)`).

**Tried.**  `p24_via.c`: 24 of 24 counted lines, three shapes (strict then strict, strict then non-strict, non-strict then non-strict), all "same".  `p5_mid_div2.c`, `p7_mid_shift.c`, `p8_sym_via.c`, `p15_body_phi.c`, `p22_select.c`, `p23_chain.c`, `p26_mixed.c`: 11 to 21 of 24, "same".

**Open.**  Nothing.

## `sv_sym_query`

- hash: 3019125284
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether a <= b + c at `block`, as one bounded query: 32 steps of its own, the function-wide sym_budget, depth 10.

**Needs.**
1. a and b are values.
2. The budget limits work and is never a source of facts: running out answers "no".

**Checked by.**
1. The callers: `sv_sym_verdict` `vrp.c:1936` and `sv_minmax_arm` (`vrp.c:2832`).
2. `vrp.c:1908-1909` and `sv_sym_le` `vrp.c:1846`, both answering 0.

**Tried.**  Every program from `p5_mid_div2.c` on: 4 of 5 counted lines, all "same".  Line 1909, the exhausted budget, never ran.

**Open.**  Nothing.

## `sv_loop_control`

- hash: 38aad7d69a
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Whether the compare being decided controls a loop through v: v is a loop phi of the compare's own block, or the compare closes a block with a back edge.

**Needs.**
1. "Yes" must be safe; it only refuses the symbolic proof.
2. "No" must not be hiding an unsound proof: this is a compile-time guard, so it is exactly as good as `sv_sym_le`.

**Checked by.**
1. `sv_sym_verdict` `vrp.c:1948-1949` answers -1.
2. NOTHING; it is the soundness of `sv_sym_le` (see `sv_sym_le_phi` and `sv_sym_le_via`).

**Tried.**  `p26_mixed.c`: 8 of 8 counted lines; `p5_mid_div2.c` to `p30_clamp.c` otherwise: 7 of 8.  All "same".

**Open.**  `sv_minmax_arm` (`vrp.c:2847-2848`) calls `sv_sym_query` without asking `sv_loop_control`, so a min/max select in a loop header is proved symbolically; that is the one way round this guard, and it is sound as long as `sv_sym_le` is.

## `sv_sym_verdict`

- hash: 752da6bde3
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Decides `a tok b` over two 32-bit registers from symbolic bounds: 1, 0 or -1.

**Needs.**
1. a and b are 32-bit register values.
2. An unsigned token is the signed one only when both operands' ranges are known and non-negative.
3. A verdict of 1 or 0 is a fact at s->block.
4. A compare that controls a loop is left undecided.

**Checked by.**
1. `vrp.c:1935-1937`.
2. `vrp.c:1938-1945`.
3. `vrp.c:1952-1960`: LT is "a <= b - 1" or its negation "b <= a"; LE is "a <= b" or "b <= a - 1"; EQ and NE need a strict order in one direction.  The caller has already asked `sv_rel_holds` for the direct relation (`vrp.c:2681-2683`), which is why the proof starts at depth 0 without repeating it.
4. `vrp.c:1948-1949`.

**Tried.**  `p19_unsigned.c` (the unsigned path, lines 1943-1945), `p28_eqne.c` (the EQ/NE path, lines 1958-1960), and 9 to 17 of 23 counted lines in the others: all "same".  Lines 1937 (not a value) and 1944 (a range that is not non-negative) never ran.

**Open.**  The verdict reads operand ranges through `sv_operand_range`, which `docs/bugs/vrp-mul-in-64bit-expansion-becomes-zero.md` names.

## `sv_seed_assign`

- hash: 61f43dfa92
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Seeds dest's range from the source of an ASSIGN/LOAD: the constant when src1 is an immediate, otherwise src1's range.

**Needs.**
1. dest is a fresh single-definition value, so no kill is needed.
2. The immediate is a 32-bit constant.
3. src1's slot range is the range of the value dest receives.

**Checked by.**
1. `sv_seed_def` `vrp.c:2285-2289` (dest is neither an lval nor a symbol, and has a slot) and `sv_slot` `vrp.c:201-205` (a multi-def TEMP has no slot).
2. `vrp.c:1971-1975` (`sv_read_const32` rejects a 64-bit operand; `irop_is_immediate` already excludes a symbol and an lval).
3. `vrp.c:1977-1979`; `sv_operand_slot` `vrp.c:228-236` refuses a symbol and any deref that is not a direct VAR-slot read.  A narrowing dest is not produced: a cast lowers to SBFX/UBFX (`p16_narrow.c`, `p21_narrow_mismatch.c`).

**Tried.**  `p10_phi_ok.c`, `p11_phi_bad.c`, `p15_body_phi.c`, `p26_mixed.c`: 8 of 8 counted lines; `p1_sc.c`-`p4_uh.c`: 4 of 8.  All "same".

**Open.**  Nothing.

## `sv_seed_width`

- hash: ad6f948f3d
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Intersects dest's range with the bound a narrow memory read puts on it: [0,255] or [-128,127] for an 8-bit source, [0,65535] or [-32768,32767] for a 16-bit one, by src1's signedness.

**Needs.**
1. src1 is a memory read.
2. src1's btype and is_unsigned are the width and the extension of the value dest receives.
3. The bound is a fact about the value whatever dest's own type is.

**Checked by.**
1. `vrp.c:1985`.
2. NOTHING in this function.  The frontend keeps a plain LOAD's src1 and dest at one width and signedness and narrows with a separate SBFX/UBFX (`p16_narrow.c`, `p21_narrow_mismatch.c`); `sv_seed_def` reads the width from the *dest* for LOAD_INDEXED/LOAD_POSTINC (`vrp.c:2309-2315`), so the two agree only because a plain LOAD carries both.
3. `vrp.c:1987-1990`: the bound is the width's own domain, so it holds for any dest type.

**Tried.**  `p1_sc.c`, `p2_uc.c` (the 8-bit branch), `p3_sh.c`, `p4_uh.c` (the 16-bit branch), `p21_narrow_mismatch.c` (5 of 7): all "same".

**Open.**  Nothing.

## `sv_seed_addsub`

- hash: d26ceab16d
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Seeds dest's range for `dest <- a +/- b`: the sum or difference of the operand ranges when it fits int32, clamped to int32 when signed overflow is undefined, and tightened by a dominating order of a and b for a SUB.

**Needs.**
1. src1's range is src1's own range and src2's is its range after q's fused shift.
2. The int64 arithmetic cannot overflow.
3. The clamp is allowed only when the operation's signed overflow is undefined.
4. The relation that tightens a SUB is a signed order holding at the instruction, and the SUB has no fused shift.
5. An empty range is not seeded.

**Checked by.**
1. `vrp.c:2000` (`sv_operand_range` for src1, `sv_src2_range` for src2).
2. `vrp.c:2003-2004`: both ranges are int32, so the sum stays inside int64.
3. `vrp.c:2005-2012`: the else-if is guarded by the nsw of `vrp.c:1997`, and it is entered only when the range leaves int32 on one side and stays inside it on the other.
4. `vrp.c:2014-2023`: `sv_rel_holds` at s->block, which the walk sets to q's block (`vrp.c:4567`), and the shift test at 2014.
5. `vrp.c:2025`.

**Tried.**  `p27_addsub_rel.c` and `p30_clamp.c`: 23 of 27 counted lines each, the first covering all four relation branches, the second the clamp.  `p5_mid_div2.c`, `p9_bias.c`, `p17_span_merge.c`, `p18_span_phi.c`, `p26_mixed.c`: 21 to 23 of 27.  All "same".

**Open.**  The operand ranges come from `sv_operand_range`, which `docs/bugs/vrp-mul-in-64bit-expansion-becomes-zero.md` names.

## `sv64_word`

- hash: c7d424e446
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Returns the unsigned 32-bit word of `op` as a 64-bit range: its range when `sv64_src32` knows it non-negative, else [0, 2^32-1].

**Needs.**
1. `op` is at most 32 bits wide, so the fallback [0, 2^32-1] covers it.
2. The range `sv64_src32` returns describes the word `op` contributes to UMULL / PACK64.

**Checked by.**
1. Line 733 -> `sv64_src32` line 655 rejects wider btypes before the fallback can be taken.
2. `sv64_src32`: `sv_operand_range` is the range of the slot `op` reads; the def-shape cases bound the same register.

**Tried.** s1.c, s4.c: UMULL and PACK64 on masked, shifted, unsigned-char and signed-char operands (all judged same).

**Open.** A narrow source sign-extended into its register and read as INT64 by UMULL was not looked at.

## `sv64_fill`

- hash: d079aba2cf
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Returns the smallest all-ones mask (2^k-1) covering every set bit of v (0 for 0).

**Needs.** 1. `v` is a plain uint64_t.
**Checked by.** 1. Lines 748-754: standard smear; callers pass `ahi | bhi` of two uint64_t.

**Tried.** s4.c: OR and XOR of ranged 64-bit values (same).

**Open.** nothing

## `sv64_count`

- hash: d557c7216f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Gives the range [c1,c2] of a 64-bit shift count and returns 1 only when it lies within [0,63].

**Needs.**
1. An immediate count is a plain immediate (not a symbol, not an lvalue).
2. A register count is 32-bit and its range is known, non-negative and at most 63.

**Checked by.**
1. Line 763.
2. Line 767 -> `sv64_src32` (rejects INT64 counts), line 769.

**Tried.** s4.c: `<<`, `>>` by `n & 7`, `n & 63`, `n % 64` and by constants (same). Lines 767-770 only ran for counts the front end turned into immediates.

**Open.** A count whose scoped range comes from a guard (a register on line 767 with a range) was not exercised.

## `sv64_dominating_uge`

- hash: 3b39770e3c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Answers whether a `CMP a,b` on the chain of single-predecessor idoms above `block` proves a >=u b (UGE, UGT, EQ, or the swapped ULE, ULT, EQ).

**Needs.**
1. Every step from `block` upwards is entered from its idom alone, so the guard dominates `block`.
2. The last two real instructions of the guarding block are that CMP and the JUMPIF it feeds.
3. `block` is exactly one of the JUMPIF's two edges.
4. The CMP names the same operands, same addressing mode, as the SUB.
5. The CMP is a 64-bit compare: `sv_same_operand` ignores btype.
6. No entry into `block` besides its listed predecessor.

**Checked by.**
1. Line 789.
2. Lines 792-795.
3. Lines 801-803.
4. Lines 806, 809.
5. NOTHING in this function; only that an INT32 and an INT64 view of one vreg are the same zero-extended word (sign extension makes a PACK64).
6. NOTHING (bug class hidden-entry names no guard line).

**Tried.** p1.c (dump only): comparing `(uint32_t)x` with `(uint32_t)y` makes ASSIGN copies with their own vregs, so no match is possible. s1.c, s4.c: UGE, UGT, EQ, swapped forms and a nested guard on ranged x and y, result read back through `> 255` (same). p3.c: a function with `goto *lp` into the guarded block does not reach the SSA passes at all (absent from the IR dump), so the hidden entry cannot be tried.

**Open.** Lines 807-811 (swapped operand order) never fired: the front end writes `y <= x` and `y == x` as `x >= y` / `x == y`. The hidden-entry condition stays untested.

## `sv64_meet`

- hash: 8dd43ac1c9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Intersects [lo,hi] into r and returns 1 when r narrowed; an empty meet leaves r alone.

**Needs.**
1. Both ranges describe the same single-definition value.
2. An empty meet means the path is dead, so keeping the old range is sound.

**Checked by.**
1. `vrp.c: sv64_slot` rejects multi-def slots at every caller.
2. Callers are the base pass and the two seeders; an empty meet keeps a range that was already sound.

**Tried.** s1.c-s6.c (same).
**Open.** nothing

## `sv64_refine`

- hash: e07bef0cf0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Narrows the scoped range of `slot` to its intersection with [lo,hi] and logs the old value for the walk's undo.

**Needs.**
1. `slot` is a 64-bit-trackable slot of the compared value.
2. [lo,hi] holds for that value on the edge being entered.
3. The narrowing is undone when the dominated region is left.

**Checked by.**
1. Callers test `>= 0` (lines 1240-1259, 2935); `sv64_slot` for single definition.
2. `sv64_enter_cmp` and `sv64_enter_and_test` derive it from the edge's effective token.
3. `vrp.c: sv_apply_edge` runs inside the dominator walk; `sv_record_phi_edges` resets to its mark (lines 4502, 4529).

**Tried.** s1.c, s5.c, s6.c: every token of `sv64_enter_cmp` and the AND-test, signed and unsigned, read back through `/` and `%` folds (same).

**Open.** Whether the AND-test's source register can be a 32-bit-defined vreg read with another extension was not checked.

## `sv64_dest_slot`

- hash: 2476a24c23
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Returns the tracking slot of a 64-bit register dest, or -1.

**Needs.**
1. The dest is a non-lvalue, non-symbol INT64 register.
2. The slot has one definition in total.

**Checked by.**
1. Line 1027.
2. Line 1029 -> `sv64_slot` -> `ssa_opt_def_total`.

**Tried.** s1.c-s6.c (same).
**Open.** nothing

## `sv64_phi_hull`

- hash: a68f97abfa
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Returns the hull over all operands of a non-loop 64-bit phi: the per-edge record when there is one, else the operand's current range.

**Needs.**
1. The phi is not a loop phi, so each operand's range is a range of the value that arrives.
2. Every operand has a range.
3. The per-edge record was taken under that edge's condition.

**Checked by.**
1. Line 1035 -> `sv_phi_is_loop_phi`.
2. Line 1048 returns 0.
3. `vrp.c: sv_record_phi_edges` applies `sv_apply_edge` before reading.

**Tried.** s4.c: diamond, three-way, guarded-edge and loop-phi merges (same).

**Open.** Lines 1044-1045 (per-edge record) ran in s4.c only. A pred visited after the merge block leaves no record and the operand's unscoped range is used; sound, untested as a narrowing.

## `sv64_base_pass`

- hash: f16502e192
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Computes the flow-insensitive base range of every 64-bit def and non-loop phi by rounds of `sv64_eval` + `sv64_meet` until they settle (at most 8).

**Needs.**
1. Without loop phis the value graph is acyclic, so the rounds converge and every stored range is sound when they stop.
2. Rounds only narrow, so stopping after 8 is merely imprecise.
3. `s->cap` bounds every slot index used for base64 and cur64.

**Checked by.**
1. `sv64_phi_hull` line 1035.
2. `sv64_meet` lines 985-990.
3. Line 1078 allocates 2*cap; `s->cap = temp_cap + param_cap + var_cap` (`vrp.c: ssa_opt_vrp`).

**Tried.** s1.c-s6.c (same).
**Open.** A dependency chain longer than 8 rounds was not built.

## `sv64_seed_def`

- hash: d7af0df2bc
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** During the walk, re-evaluates the def at `idx` under the ranges in scope and meets the result into the base tier.

**Needs.**
1. The def's value is fixed, so a fact at the def holds at every use.
2. The scoped operand ranges `sv64_eval` reads are the ranges of those operands at this point.

**Checked by.**
1. Line 1117 -> `sv64_dest_slot` (single definition).
2. `sv64_eval` reads only the operands of the instruction at `idx`; the scopes belong to the dominator walk (`sv_visit`).

**Tried.** s4.c: defs under guards (`if (a > 10) d = a + 5`, `if (a < b) v = a - b + 1000`) and inside loops (p7, p8), read back through `>` folds (same).

**Open.** A def inside a loop whose operand range is refined by a guard holding on only some iterations of that loop was not constructed.

## `sv64_seed_phis`

- hash: 18c2a5e555
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** On entering `block`, meets a non-loop 64-bit phi's hull into the base tier when the phi's slot has no scoped range yet.

**Needs.**
1. As `sv64_phi_hull`.
2. The block's phis are in `s->ctx->ssa->block_phis[block]`.

**Checked by.**
1. Line 1132 -> `sv64_phi_hull`.
2. Line 1128.

**Tried.** s4.c (p1, p2, p9, p10: same).
**Open.** nothing

## `sv64_verdict`

- hash: 6a8a97bdad
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Decides `[alo,ahi] tok [blo,bhi]` as unsigned: 1 always, 0 never, -1 unknown; signed tokens only when both upper bounds are below 2^63.

**Needs.**
1. Signed LT/GE/LE/GT read as unsigned only when no value reaches 2^63.
2. Each unsigned case is a valid implication between interval endpoints.

**Checked by.**
1. Line 1143.
2. Lines 1150-1161, checked case by case.

**Tried.** s1.c, s5.c, s6.c: every token on unsigned and signed 64-bit values from INT64_MIN to UINT64_MAX and on ranged values (same).

**Open.** ULE (1152-1153) and NE (1160-1163) never ran: the front end writes `x <= y` as a swapped `y >= x`.

## `sv64_cmp_sides`

- hash: 86f0dc9702
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Returns the two INT64 sides of a CMP, or the tested side and a zero constant for TEST_ZERO; 0 for anything else.

**Needs.**
1. The CMP carries no fused barrel shift (the range would describe the unshifted register).
2. Both sides (or the tested one) are INT64.

**Checked by.**
1. Line 1172.
2. Lines 1175, 1183.

**Tried.** s1.c-s6.c (same).
**Open.** nothing

## `sv64_cmp_verdict`

- hash: 98f212e9ef
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Verdict of a 64-bit compare from its sides' ranges through `sv64_verdict`; -2 when it is not a 64-bit compare or cannot be decided.

**Needs.**
1. Both sides have a range, else -2 and the int32 logic decides.
2. The token is the consumer's token between src1 and src2 as written.

**Checked by.**
1. Lines 1200-1203.
2. `vrp.c: sv_cmp_verdict` passes tok unchanged; the IR writes `CMP #c, x` with the token between them (s1.c dump).

**Tried.** s1.c, s5.c, s6.c: register/constant and register/register compares behind SETIF and JUMPIF (same).
**Open.** nothing

## `sv64_enter_cmp`

- hash: ad39c6d747
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** On entering a block over an edge of a 64-bit compare, refines each side's slot by the condition that holds on that edge.

**Needs.**
1. `eff_tok` holds on the edge into the block.
2. Signed tokens are converted only when both upper bounds are below 2^63.
3. Each refinement is implied by the token: ULT a in [0,bhi-1], b in [alo+1,MAX]; ULE; UGT; UGE; EQ each side to the other's range; NE only against a constant other side.
4. An unknown register side is [0,MAX], which keeps the refinements on the other side valid.
5. No hidden entry into the block.

**Checked by.**
1. `vrp.c: sv_apply_edge` lines 3036-3046 (a block on both or neither edge returns).
2. Line 1230.
3. Lines 1237-1266.
4. Lines 1219, 1225-1226 (an immediate without a value stops the refinement).
5. NOTHING.

**Tried.** s1.c, s5.c, s6.c: `x op y` and `y op x` for <, <=, >, >=, ==, != on unsigned and signed 64-bit values, the refined value read back through `/` and `%` folds; p3.c for the hidden entry (not reachable, see `sv64_dominating_uge`).

**Open.** ULE and UGT (1243-1252) never run: the front end emits them as swapped UGE and ULT. NE against a register holding a constant (1265-1266) ran in no program.

## `sv64_enter_and_test`

- hash: 61a79158ca
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** For an edge of `T = x AND #k ; T ==/!= 0` with 64-bit x, refines x to [0, ~k] on ==0 and to [lowbit(k), MAX] on !=0.

**Needs.**
1. `k` is the whole 64-bit mask and `xslot` is the register it masks.
2. T is tested as a 64-bit whole.

**Checked by.**
1. `vrp.c: sv_enter_and_test` lines 2915-2932 (equal btypes, plain immediate, `is64`) and 2934-2935.
2. Same.

**Tried.** s1.c: masks 0xF000000000000000, 0x10 and bit 63 on values from 0 to UINT64_MAX, x read back through `/ 2^60` and `< 16` (same).

**Open.** nothing

## `sv_value_vr`

- hash: 91cadd7134
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Returns the SSA value a CMP operand names: a register read of a single-def TEMP, or a stable PARAM/VAR; else -1.

**Needs.**
1. The operand is a plain register read.
2. A TEMP has exactly one definition; a PARAM/VAR is stable.

**Checked by.**
1. Line 1293.
2. Lines 1296 (`sv_slot`), 1299.

**Tried.** s2.c, s5.c: relations on edges and merges over parameters, temps and locals (same).
**Open.** Lines 1297, 1300 (untrackable, multi-def) never ran in these programs; they are the "no" side.

## `sv_def_block`

- hash: e278fffd88
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Returns the block holding vr's definition (its phi block, or its def instruction's block); -1 for an entry value.

**Needs.** 1. `def_phi_block` / `def_instr` describe vr's only definition.
**Checked by.** 1. Callers reach it through `sv_value_vr` (single definition); line 1312 bounds the index.

**Tried.** s2.c, s4.c, s5.c (same).
**Open.** nothing

## `sv_term`

- hash: c662d7615a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Caches per predecessor its closing `CMP ; JUMPIF` (operands, token, both edges); state 2 only for an unshifted, non-volatile CMP.

**Needs.**
1. The JUMPIF is the last real instruction and the CMP the one right before it.
2. That CMP is the one feeding the JUMPIF.
3. Volatile and barrel-shifted compares are left out.

**Checked by.**
1. Lines 1327-1331.
2. Lines 1334-1335: the IR keeps the flags producer adjacent to its consumer.
3. Line 1334; `sv_edge_cmp` rejects a block that is on both or neither edge.

**Tried.** s2.c: rotated loops, do-while, merges, switch (same).

**Open.** Lines 1332 (no instruction before the JUMPIF) and 1335 never ran.

## `sv_edge_cmp`

- hash: ab3496b46b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Gives the CMP operands and the token holding between them on the edge pred->block; 0 unless block is exactly one of the two edges and both sides share a 32- or 64-bit btype.

**Needs.**
1. `sv_term` is in state 2.
2. block is exactly one of the two edges.
3. The negated token of a fall-through is valid, and both sides have one btype.

**Checked by.**
1. Line 1347.
2. Line 1350.
3. Line 1356.

**Tried.** s2.c, s4.c, s5.c (same).
**Open.** nothing

## `sv_value_const`

- hash: f29b01a2c0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Tells whether value v is a 32-bit constant copied into a single-def register, and gives the constant.

**Needs.**
1. v has one definition in total.
2. That definition is an ASSIGN or LOAD of a plain immediate value.

**Checked by.**
1. Line 1366.
2. `vrp.c: sv_classify_operand` (op check; `sv_read_const32` rejects INT64 but not an lvalue immediate).

**Tried.** s2.c, s5.c: rotated loops whose entry guard compares the initial #0 (same).

**Open.** `sv_read_const32` accepts an lvalue immediate, which is an address read through, not a value: a LOAD from `*(int *)ADDR` would pass as the constant ADDR. Not tried; using it needs a compare against that very number or the two-constants branch of `sv_rel_merge`.

## `sv_op_is`

- hash: 5146ae3cc7
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Whether a CMP operand denotes value v: v's own register, or an immediate equal to the constant v holds.

**Needs.**
1. An immediate operand is INT32 and plain, and v is a constant equal to it.
2. A register operand has vreg v and passes `sv_value_vr`.

**Checked by.**
1. Line 1378.
2. Line 1381.

**Tried.** s2.c, s5.c: entry edge `#0 < n` and back edge `i < n` of rotated loops (same).

**Open.** Line 1379 depends on `sv_value_const`'s open point.

## `sv_edge_rel`

- hash: 2a3d61cf1d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Reads the relation the closing compare of pred states on the edge pred->block over the values a and b, in either order; 0 when it does not match them.

**Needs.**
1. `sv_edge_cmp` describes the edge.
2. Each CMP operand denotes a or b, in one of the two orders.

**Checked by.**
1. Line 1390.
2. Lines 1396-1401.

**Tried.** s2.c, s5.c: `x <= y`, `y < x`, `x < n`, `i < n` on both loop edges, 32- and 64-bit (same).
**Open.** nothing

## `sv_rel_match`

- hash: fae6fed244
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Whether a known `x t y` implies `a want b`, directly or with the operands swapped.

**Needs.**
1. `vrp_cmp_implies` and `vrp_swap_cmp_tok` are right for the tokens passed.
2. When a == b the direct form is tried first.

**Checked by.**
1. `cond_util.c: vrp_cmp_implies`, `vrp_swap_cmp_tok`.
2. Line 1410.

**Tried.** s2.c, s4.c, s5.c (same).
**Open.** Line 1417 (swap has no token) never ran.

## `sv_value_on_edge`

- hash: dd0744067a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Gives the value v carries on the edge pred->block: the phi operand for that pred when block's phi defines v, else v when its definition dominates block.

**Needs.**
1. A phi-defined v has an operand for pred.
2. An instruction-defined v is offered only when its block dominates `block`.

**Checked by.**
1. Lines 1426-1432.
2. Line 1437.

**Tried.** s2.c, s5.c: loop headers with back edges and merges with phi-defined values (same).

**Open.** Lines 1428, 1432 (phi or operand missing) never ran.

## `sv_rel_merge`

- hash: 537398ae45
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Whether `a want b` holds on entry to `block` because every listed predecessor's own closing compare establishes it, or both values are constants that satisfy it.

**Needs.**
1. Every predecessor is listed (no hidden entry).
2. On each edge the relation is read between the values that edge carries.
3. The two-constants fallback is for INT32 only and only when `evaluate_compare_condition(ka, kb, want)` is 1.

**Checked by.**
1. NOTHING.
2. `sv_value_on_edge` per edge, `sv_edge_rel` with ak and bk.
3. Lines 1462-1463.

**Tried.** s2.c, s5.c: two- and three-way merges guarded alike on every edge, loop headers (entry `#0 < n`, back edge `i < n`); p3.c for the hidden entry (not reachable).

**Open.** Lines 1458-1460 and 1463-1466 never ran: the two-constants fallback was reached by no program.

## `sv_rel_at`

- hash: 0ac93a13fe
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Whether `a want b` holds at `block`: the edge from its single idom predecessor says so, or a merge on the idom chain establishes it on all its edges.

**Needs.**
1. A fact on entry of a dominator still holds at `block`.
2. The single-predecessor edge has pred == idom.
3. A block with one listed predecessor has no other, hidden one.

**Checked by.**
1. SSA values are not redefined; `sv_value_on_edge` rejects values not live at the ancestor.
2. Line 1478.
3. NOTHING.

**Tried.** s2.c, p4.c: spans `y - x` under `x <= y`, unsigned divisors under `x < y`, loop bodies, guarded subtractions several blocks down (same). p3.c: hidden entry not reachable.

**Open.** The walk stops after 32 steps (line 1473); that only misses a fact.

## `sv_rel_holds`

- hash: cec291a3c3
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Whether `a want b` holds at `block` for two registers: `sv_rel_at` with the token, or an unsigned order taken from the signed one when the lower side is known non-negative.

**Needs.**
1. Both operands name SSA values of one 32- or 64-bit btype.
2. The side that must be non-negative is the lower one: a for LT/LE, b for GT/GE.
3. That non-negativity is read in the same scope `sv_rel_at` is asked about.

**Checked by.**
1. Line 1496.
2. Line 1504.
3. Line 1506: `sv_operand_range` on `lower` in the current block's scope.

**Tried.** s2.c, p4.c: `(unsigned)x > (unsigned)y` under `x <= y` with x non-negative or possibly negative (une..une4), unsigned `/` and `%` by a related divisor (same).

**Open.** The unsigned step is limited to INT32 (line 1502); 64-bit unsigned relations rest on `sv_rel_at` alone.

## `sv_nsw`

- hash: d2bbf499a0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Whether dest, src1 and src2 are signed 32-bit operands whose overflow is undefined (no -fwrapv, INT32, none unsigned).

**Needs.**
1. Every unsigned 32-bit type marks its operands `is_unsigned`.
2. `s->wrapv` is set under -fwrapv.

**Checked by.**
1. Line 1513.
2. Line 1512; `vrp.c: ssa_opt_vrp` reads `opt_wrapv`.

**Tried.** s2.c: uint32_t and unsigned struct fields; `x - y` under `x <= y` must stay >= 2^31, `(x + y) / 2u` with x = y = 0x80000000 must be 0 (same).

**Open.** `unsigned long` was only tried in a form that does not separate 32-bit from 64-bit hosts. Arithmetic on an enum type was not tried.

## `sv_shift_range`

- hash: ebd6ec7544
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** Range of a register under a fused barrel shift: LSL from the known range when the result fits int32; LSR [0, 0xFFFFFFFF>>amt] unless the range is one-sided; ASR from the range or the full int32 bounds.

**Needs.**
1. Kind 1 is LSL, 2 LSR, 3 ASR, amount in [0,31].
2. The range passed in is the unshifted register's.
3. The consumer uses the shifted register as a 32-bit word.

**Checked by.**
1. `source/opt/flat/fusion/barrel_shift.c: tcc_ir_barrel_shift_fusion` (nothing in this function).
2. `vrp.c: sv_src2_range` (INT32 register, its own range).
3. Same file: only ADD/SUB/CMP consumers get an encoding.

**Tried.** s3.c, s5.c: shifts of known, negative, masked and unknown ranges feeding `+`, `-` and compares, in and out of loops (same).

**Open.** LSL with a known range (1522-1527) and LSR of a known non-negative range (1531-1533) ran in no program. The kind numbering was read from the fusion code, not tested.

## `sv_read_const32`

- hash: 503f5e48e5
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Reads a non-64-bit immediate as its sign-extended low 32 bits and returns 1, or rejects an INT64 operand with 0.

**Needs.** 1. The operand is a numeric immediate, not a symbolic/lval address. 2. IMM32/I64 input has the intended low-word representation.

**Checked by.** 1. `sv_operand_range`:247 requires `irop_is_plain_imm`; NOTHING at `sv_read_cmp`:316 and `sv_classify_operand`:378, which require only `irop_is_immediate`. 2. The explicit `(int32_t)` cast at line 117 and `irop_get_imm64_ex`:1854-1861.

**Tried.** 1. `sym_cmp.c`, `phi_symbols.c`, and `integer_phi_symbols.c`: all `same`, but none reached the suspect constant decode. 2. `range_math.c`, `boundaries.c`, `narrow_stable.c`, and `range64.c`: all `same`.

**Open.** A symbolic-immediate consumer remains unproven; the C probes lowered away from that path.

## `sv_fold_cmp`

- hash: 1c46a524f2
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Decides a comparison over an interval when both endpoints have the same verdict, otherwise returns unknown.

**Needs.** 1. `[lo,hi]` is a valid sign-extended int32 interval and `c` is in that domain. 2. The token is supported. 3. Unsigned endpoint reasoning is used only where unsigned order is monotone over the interval.

**Checked by.** 1. The SVRange invariant at lines 37-41 and `sv_set`:479-485; `c_ok` at `sv_cmp_verdict`:2651-2652. 2. `evaluate_compare_condition`:18-41 and lines 127-130. 3. The mixed-sign rejection at lines 124-126.

**Tried.** `range_math.c`, `phi_ranges.c`, and `boundaries.c`: all `same`.

**Open.** Nothing.

## `sv_range_verdict`

- hash: d5f7e1ac4e
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns always/never/unknown for `x tok c` over `[lo,hi]`, with direct equality and inequality handling.

**Needs.** 1. The interval is valid and ordered. 2. Equality uses interval membership; other tokens use sound endpoint folding.

**Checked by.** 1. SVRange invariant at lines 37-41. 2. Lines 137-145 and `sv_fold_cmp`:124-131.

**Tried.** `range_math.c`, `phi_ranges.c`, `phi_guards.c`, `phi_store.c`, and `redefined_phi.c`: all `same`.

**Open.** Nothing.

## `sv_interval_for`

- hash: d82a82b7d8
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Constructs the single signed-int32 interval implied by a supported comparison, or returns 0 when none is represented.

**Needs.** 1. `c` is a sign-extended int32 constant. 2. A swapped compare has its token swapped before interval construction. 3. Endpoint arithmetic handles int32 boundaries without overflow.

**Checked by.** 1. `sv_apply_edge`:3056-3058 requires `cmp.c_ok`. 2. `sv_apply_edge`:3059-3061. 3. Lines 153-160 use int64 arithmetic and reject underflowing/overflowing strict bounds.

**Tried.** `range_math.c`, `boundaries.c`, `rotated_loops.c`, `phi_guards.c`, and `range64.c`: all `same`.

**Open.** Nothing.

## `sv_range_verdict2`

- hash: 0a91b47bdb
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Decides a register/register comparison from two intervals, converting unsigned order to signed order only for non-negative ranges.

**Needs.** 1. Both intervals are valid and ordered. 2. Both operands describe the actual compared values. 3. The extrema tests and disjoint/singleton equality tests are exhaustive.

**Checked by.** 1. `sv_operand_range`:242-257 supplies both intervals at `sv_cmp_verdict`:2679-2680. 2. Barrel shifts are rejected at lines 2672-2675 and dereference slots by `sv_operand_slot`:228-236. 3. Lines 170-184 implement the guards and extrema cases.

**Tried.** `range_math.c` (`register_pair` and `unsigned_pair`): `same`.

**Open.** Nothing.

## `sv_slot`

- hash: e99ff9abe9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Maps a trackable TEMP, stable PARAM, or stable VAR to its range slot and rejects every other vreg.

**Needs.** 1. Positions are in their allocated arrays. 2. A TEMP names one value, including the phi-plus-in-place-redefinition case. 3. PARAM/VAR stability excludes writes, address exposure, and volatile VARs.

**Checked by.** 1. Lines 193-200 and 210-219. 2. Line 203 rejects `def_count > 1`; NOTHING for `ssa_opt_def_total(vi) > 1`, unlike `sv64_slot`:588-589. 3. Initialization at lines 4697-4710 and 4721-4732.

**Tried.** 2. `phi_store.c`, `redefined_phi.c`, `ternary_phi.c`, and `rotated_loops.c`: all `same`. 3. `narrow_stable.c`, including `addressed_param`: `same`.

**Open.** The tested source forms did not demonstrate a wrong phi-plus-in-place TEMP range, but that metadata case is not ruled out by line 203.

## `sv_operand_slot`

- hash: 7e166f2cae
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the slot for a direct operand read, rejecting symbols, non-vregs, and dereferences.

**Needs.** 1. A symbol or dereference must not borrow its base slot's range. 2. A direct local VAR-slot read is distinguished from a pointee read.

**Checked by.** 1. Lines 228-235. 2. The VAR/local/llocal tests at lines 233-235, followed by `sv_slot` at line 236.

**Tried.** `range_math.c`, `narrow_stable.c`, `redefined_phi.c`, and `range64.c`: all `same`.

**Open.** Nothing.

## `sv_operand_range`

- hash: 8f68a5794b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns a singleton range for a plain 8/16/32-bit immediate or the current valid range of a direct operand slot.

**Needs.** 1. Unsupported widths and non-plain immediates are rejected. 2. Non-immediates have a trackable slot with a valid range.

**Checked by.** 1. Lines 242-248. 2. Lines 252-257 and `sv_operand_slot`:228-236.

**Tried.** `range_math.c`, `phi_guards.c`, `ternary_phi.c`, and `range64.c`: all `same`.

**Open.** Nothing.

## `sv_read_cmp`

- hash: 7975235015
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Decodes CMP against an immediate or TEST_ZERO against zero, recording the compared operand, slot, constant, and operand swap.

**Needs.** 1. Fused shifts are absent. 2. TEST_ZERO has an integer 8/16/32-bit operand. 3. Callers swap the token when operands were exchanged. 4. `c_ok` means a numeric plain int32 constant, not a symbolic/lval immediate.

**Checked by.** 1. Lines 278-282. 2. Lines 284-290. 3. `sv_cmp_verdict`:2622-2623 and `sv_apply_edge`:3059-3061. 4. Line 316 calls `sv_read_const32` after only line 309's immediate test; NOTHING requires `irop_is_plain_imm(cs2)`.

**Tried.** 1-3. `range_math.c`, `rotated_loops.c`, `phi_ranges.c`, and `range64.c`: all `same`. 4. `sym_cmp.c`, `phi_symbols.c`, and `integer_phi_symbols.c`: all `same`, without reaching the suspect decode.

**Open.** Symbolic/lval immediate decoding remains a doubtful, unconfirmed path.

## `sv_phi_is_loop_phi`

- hash: 1fd38b0953
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Conservatively identifies a phi with a back-edge operand, treating missing metadata and malformed predecessors as loop phis.

**Needs.** 1. The phi belongs to `dest_vr`. 2. A back edge is recognized by header dominance of its predecessor. 3. Unknown metadata fails safe.

**Checked by.** 1. `sv_phi_for`:354-356 matches the destination. 2. Lines 337-342 and `tcc_ir_cfg_dominates`:625-643. 3. Lines 335-336 and 340-342.

**Tried.** `phi_ranges.c`, `rotated_loops.c`, `phi_store.c`, and `range64.c`: all `same`.

**Open.** Nothing.

## `sv_phi_for`

- hash: 9b70b54116
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Looks up the phi defining a vreg and returns NULL when there is none.

**Needs.** None beyond the types.

**Checked by.** Lines 349-357.

**Tried.** No dedicated program; lookup inspection only.

**Open.** Nothing.

## `sv_classify_operand`

- hash: b933e19a4b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Classifies a phi operand as a constant or stable source slot through zero or one ASSIGN/LOAD definition, rejecting other shapes.

**Needs.** 1. `def_instr` is the sole definition of the value. 2. An immediate source is plain numeric data. 3. Loads/copies use only stable direct source slots and have no fused shift. 4. Callers abort on rejection.

**Checked by.** 1. Lines 368-371 read `def_instr` but NOTHING checks `def_count == 1` or `ssa_opt_def_total(vi) == 1`. 2. NOTHING at line 378 requires `irop_is_plain_imm(src)`. 3. Lines 372-375 and 384-389. 4. `sv_resolve_range`:414-415 and `sv_backprop_phi_eq`:455-456.

**Tried.** 1. `ternary_phi.c`, `phi_store.c`, and `redefined_phi.c`: all `same`. 2. `phi_symbols.c` and `integer_phi_symbols.c`: `same`, without reaching this classification. 3-4. `phi_ranges.c`, `phi_guards.c`, and `rotated_loops.c`: all `same`.

**Open.** Multi-definition and symbolic-source cases remain unproven despite clean source-level probes.

## `sv_resolve_range`

- hash: 37e0b3be13
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Resolves a vreg's own scoped range, a constant definition, or a stable source slot's range.

**Needs.** 1. An own-slot range describes the current value. 2. Classification is sound and a source range is valid. 3. Failure returns 0 without an answer.

**Checked by.** 1. Lines 405-410, subject to `sv_slot`:203's open multi-definition condition. 2. Lines 414-425 and `sv_classify_operand`:368-399. 3. Lines 414-415 and 427.

**Tried.** `phi_ranges.c`, `phi_guards.c`, `ternary_phi.c`, `phi_store.c`, and `range64.c`: all `same`.

**Open.** Inherits `sv_classify_operand`'s symbolic and multi-definition questions.

## `sv_phi_excludes_const`

- hash: 172256785a
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Proves that no operand of a nonempty phi can equal K when every resolved operand interval excludes K.

**Needs.** 1. Empty phis and unresolved operands fail safe. 2. Every operand range is sound for its edge. 3. The caller excludes loop phis.

**Checked by.** 1. Lines 433-439. 2. Lines 437-441 and `sv_resolve_range`:405-427. 3. `sv_cmp_verdict`:2660-2662.

**Tried.** `phi_ranges.c`, `phi_guards.c`, `ternary_phi.c`, and `phi_store.c`: all `same`.

**Open.** Inherits `sv_resolve_range`'s open preconditions.

## `sv_backprop_phi_eq`

- hash: 1e9b9799e4
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** On a phi-equals-K edge, refines the unique nonconstant stable source to K when no constant operand can also produce K.

**Needs.** 1. The phi is non-looping and every operand is classifiable. 2. Exactly one stable source slot can produce K. 3. Contradictory existing facts are not overwritten. 4. Updates are scoped and undoable.

**Checked by.** 1. `sv_apply_edge`:3106-3108 and lines 455-456. 2. Lines 457-468. 3. Lines 469-471. 4. Line 472 and `sv_set`:481-485.

**Tried.** `phi_ranges.c`, `phi_guards.c` (ambiguous and constant-source cases), and `phi_store.c`: all `same`.

**Open.** Inherits `sv_classify_operand`'s open preconditions.

## `sv_set`

- hash: 22b3695798
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Records an int32 range with an undo entry, dropping endpoints outside the int32 domain.

**Needs.** 1. The slot is valid and endpoints are ordered. 2. Prior state is logged before mutation. 3. Out-of-domain facts are dropped rather than truncated.

**Checked by.** 1. Slot guards at callers and ordered meets at `sv_set_intersect`:507-514 and `sv_apply_edge`:3093-3100. 2. Lines 481-485. 3. Lines 479-480.

**Tried.** Exercised by all range and phi programs; all 14 judged programs were `same`.

**Open.** Nothing.

## `sv_set_sign64`

- hash: 4df106d391
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Logs and sets a slot's 64-bit sign fact.

**Needs.** 1. The slot is valid. 2. The supplied sign follows from the edge condition. 3. Mutation is undoable.

**Checked by.** 1. `sv_enter_and_test`:2929-2931. 2. Lines 2933-2939 derive the sign from equality/inequality of a sign-bit mask. 3. Lines 490-492 and `sv_reset`:523-533.

**Tried.** `sign64.c` and `range64.c`: `same`; this setter itself was not reported as covered.

**Open.** Direct dynamic coverage of this setter was not obtained.

## `sv_set_nonzero`

- hash: 84222845c9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Idempotently logs and records that a slot is nonzero.

**Needs.** 1. The slot is valid. 2. The edge proves word-value nonzero. 3. Repeated writes do not add redundant undo entries.

**Checked by.** 1-2. `sv_apply_edge`:3065-3070 restricts this to INT32 NE-zero/unsigned-positive facts. 3. Lines 497-501.

**Tried.** `range_math.c`, `boundaries.c`, and `phi_ranges.c`: all `same`.

**Open.** Nothing.

## `sv_set_intersect`

- hash: cc455087d6
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Meets a new interval with the current one and leaves an empty meet unchanged.

**Needs.** 1. The slot is valid. 2. Existing bounds tighten in the correct direction. 3. Empty and out-of-int32 meets fail safe.

**Checked by.** 1. Callers guard their destination slots, e.g. lines 1983-1990 and 2025-2026. 2. Lines 507-511. 3. Lines 511-514 and `sv_set`:479-480.

**Tried.** `range_math.c`, `phi_ranges.c`, `range64.c`, and `sign64.c`: all `same`.

**Open.** Nothing.

## `sv_mark`

- hash: b22a80e709
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the current undo-log size as a dominator-walk watermark.

**Needs.** None beyond the types.

**Checked by.** Line 517.

**Tried.** No dedicated program; exercised incidentally by the judged range programs.

**Open.** Nothing.

## `sv_reset`

- hash: 22b0c32348
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Restores all 32-bit and marked 64-bit range entries back to a watermark.

**Needs.** 1. The watermark is no greater than the log size. 2. Every SV_LOG64 marker has a matching LIFO log64 entry. 3. Both prior states are restored exactly once.

**Checked by.** 1. `sv_record_phi_edges`:4502-4503 and 4529; domwalk callbacks at lines 4745-4750. 2. `sv64_refine`:1011-1015 pushes both entries. 3. Lines 523-533.

**Tried.** `range64.c` covered the 64-bit undo path; the other range and phi programs covered ordinary undo. All `same`.

**Open.** Nothing.

## `sv_last_real`

- hash: fdef8ca028
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Scans backward for the last non-NOP instruction and returns -1 if none exists.

**Needs.** None beyond the types and valid block bounds.

**Checked by.** Lines 539-542.

**Tried.** No dedicated program; scan inspection and incidental coverage only.

**Open.** Nothing.

## `sv_first_real`

- hash: 25b1fbe9c7
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Scans forward for the first non-NOP instruction and returns -1 if none exists.

**Needs.** None beyond the types and valid block bounds.

**Checked by.** Lines 547-550.

**Tried.** No dedicated program; scan inspection and incidental coverage only.

**Open.** Nothing.

## `sv_jumpif_edges`

- hash: 89f7e7f714
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Resolves a JUMPIF's target and fall-through blocks, returning -1 for out-of-range instruction targets.

**Needs.** 1. Target and fall-through are instruction indexes within `instr_to_block`. 2. Fall-through skips NOPs and handles function exit. 3. Ambiguous edges are rejected by callers.

**Checked by.** 1. Lines 560-563. 2. Line 561 and `ir_skip_nops_forward`:215-221. 3. `sv_apply_edge`:3039-3042 and `sv_edge_cmp`:1349-1352.

**Tried.** `range_math.c`, `phi_ranges.c`, `rotated_loops.c`, `boundaries.c`, and `sign64.c`: all `same`.

**Open.** Nothing.

## `sv64_slot`

- hash: 9610e3f5b3
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns a slot for 64-bit tracking only when a TEMP has one total definition; stable PARAM/VAR slots pass through.

**Needs.** 1. Base slot tracking is sound. 2. Phi plus instruction definitions count as multiple definitions.

**Checked by.** 1. Line 585 and `sv_slot`:193-220. 2. Lines 588-589 use `ssa_opt_def_total`.

**Tried.** `range64.c`: `same`.

**Open.** Nothing beyond the inherited PARAM/VAR stability question already checked at initialization.

## `sv64_get`

- hash: 5c8820ecf2
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the endpoint-wise tighter of the scoped and base 64-bit ranges when either is valid.

**Needs.** 1. The slot and 64-bit arrays are valid. 2. Each tier is a sound interval for the same value. 3. Missing tiers fall back to the other tier.

**Checked by.** 1. Lines 595-597 and allocation at lines 1078-1079. 2. `sv64_refine`:1002-1017 and `sv64_meet`:983-995. 3. Lines 598-601.

**Tried.** `range64.c` (`below64` and `join64`): `same`.

**Open.** Nothing.

## `sv64_operand_slot`

- hash: f7c8871124
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Combines direct-read slot lookup with the stricter 64-bit single-definition check.

**Needs.** None beyond the types and the two callee contracts.

**Checked by.** Lines 607-608.

**Tried.** No dedicated program; `range64.c` exercised it incidentally.

**Open.** Nothing.

## `sv_phi_edge`

- hash: fc7e996660
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Looks up the edge record for phi operand k, or returns NULL when records are unavailable.

**Needs.** None beyond the types; callers supply a valid operand index.

**Checked by.** Lines 614-619 and allocation/index construction at lines 4540-4556.

**Tried.** No dedicated program; phi programs exercised it incidentally.

**Open.** Nothing.

## `sv_phi_operand_range`

- hash: 8928872db6
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Prefers an operand's recorded edge-specific int32 range and otherwise resolves its current range.

**Needs.** 1. k identifies the correct operand and record. 2. A recorded range is used only when valid. 3. Fallback resolution is sound.

**Checked by.** 1. Callers iterate phi operands at lines 3520-3527 and 4505-4509. 2. Lines 625-631. 3. Line 632 and `sv_resolve_range`:405-427.

**Tried.** `ternary_phi.c` and `phi_store.c` covered both record use and resolution paths; `phi_ranges.c` and `range64.c` were also `same`.

**Open.** Inherits `sv_resolve_range`'s open preconditions.

## `sv64_operand`

- hash: 78bd95fb2e
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns a singleton unsigned 64-bit range for a plain INT64 immediate or the tracked range of a direct INT64 operand.

**Needs.** 1. Other widths and symbolic/lval immediates are rejected. 2. Non-immediates use a valid 64-bit slot. 3. Immediate bits are preserved exactly.

**Checked by.** 1. Lines 638-643. 2. Line 647 and `sv64_get`:595-602. 3. Line 644 and `irop_get_imm64_ex`:1862-1869.

**Tried.** `range64.c`, including constants above 32 bits and a non-loop phi: `same`.

**Open.** Nothing.

## `sv_writes_in`

- hash: 9ae770b0a2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when some real instruction of [lo, hi) may write memory a pointer reaches; a store into a VAR whose address is never taken does not count.

**Needs.**
1. Every op that writes reachable memory carries one of the SV_WRITES hazards (line 4231).
2. A store the exemption skips is into a VAR that no pointer can reach.
3. The callers pass the right window (the call itself excluded, the load excluded).

**Checked by.**
1. `range.c: ir_q_hazards` (op table); NOTHING in this function for an op the table under-reports.
2. line 4256 with `sv_private_var_write` (4242-4246: VAR type, not stack slot, not address-taken).
3. `vrp.c: sv_clean_path` 4275-4276, `vrp.c: sv_strnlen_var` 4355-4356, 4372.

**Tried.**  (1) var_route2/3/4.c: STORE, STORE_INDEXED, calls and a write before the VAR store in a joining predecessor; each kept the load. Plain strlen followed by setjmp (call hazard) kept the load.

**Open.**  Nothing.

## `sv_clean_path`

- hash: c1ad18a4e7
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when the only way from instruction `at` (block `to`, exclusive) back to instruction `from_idx` (block `from`, exclusive) is a chain of single-predecessor blocks with no memory write on it, and (for strnlen) one edge of the chain is taken under `r != m` or `r <u m`.

**Needs.**
1. The blocks on the way are entered only from their one listed predecessor.
2. Nothing is written in [bb->start, end) of each block on the way (the load's block included).
3. In block `from`: the call precedes the load and nothing is written after the call.
4. The edge fact is read on an edge of the chain, about the call's own result `r` against the call's own `m`.
5. `strlen` needs no fact; `strnlen` does.
6. The chain length bound returns 0, never 1.

**Checked by.**
1. line 4276 (`bb->num_preds != 1`), entry into the chain by `sv_strnlen_zero`; the CFG lists computed-goto targets, switch-table targets and asm-goto targets as predecessors (`cfg.c: cfg_build_edges`), and SSA (hence the TEMP route) is off in such functions (`ssa.c: ssa_has_unsupported_ops`).
2. lines 4275-4276 through `sv_writes_in`.
3. line 4275 (`from_idx < end`, `[from_idx + 1, end)`).
4. line 4281: `sv_edge_cmp_v(s, pred, b, r, ...)` on the edge just walked, `NE`/`ULT` only, line 4282 `sv_same_value(y, m)`.
5. `vrp.c: sv_strnlen_write` 4336 passes a vreg < 0 for `strlen`, the result for `strnlen`; line 4270 turns that into `fact`.
6. line 4271 (loop bound), line 4287.

**Tried.**  (1) A computed goto into the block holding the load, after a write to the string (h2.c, deleted): no fold, the hidden entry is a second predecessor. A hidden entry with a second write to the index (h.c, deleted): no SSA temps, nothing recognised.

**Open.**  Nothing.

## `sv_strnlen_of`

- hash: d25ff22edf
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Kind of the library call whose result VR (past plain copies) is: 1 = strnlen(BASE, m), 2 = strlen(BASE), 0 = anything else; gives the call index and m.

**Needs.**
1. VR is a single-definition TEMP, or a chain of int32 register copies of one.
2. The definition is a call.
3. The callee is a library helper (not a function of this unit) named __tcc_strnlen / strnlen or __tcc_strlen / strlen.
4. Parameter 0 is the same value as BASE.
5. For strnlen parameter 1 exists.

**Checked by.**
1. `vrp.c: sv_def_past_copies` 3846-3849 (single def, TEMP).
2. line 4296.
3. lines 4298-4301 (`ir_opt_helper_table_name` returns NULL for a symbol of this unit), 4303, 4305.
4. line 4310 (`sv_same_value(p, base)`).
5. line 4312.

**Tried.**  Nothing to try: each answer "no" is safe; "yes" needs a user function named strnlen to be taken for the helper, which `purity.c: ir_opt_helper_table_name` prevents.

**Open.**  Nothing.

## `sv_strnlen_write`

- hash: 6bfe4556a0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when the VAR write at W stores strnlen's result with its fact on the way and no write since the call, or stores a constant k that the index IX cannot have here.

**Needs.**
1. An immediate value is a plain int32 one.
2. k == 0 is excluded only when IX is known non-zero at the read.
3. Another k is excluded only when IX has a range here and k is outside it.
4. A register value is the call's result (not a load), with the path from the call to this write clean (`sv_clean_path`'s needs).
5. `v` is not an lval read.

**Checked by.**
1. lines 4330 (`irop_is_plain_imm`, `sv_read_const32`).
2. line 4331 (`sv_nonzero(s, ix, 0)`).
3. line 4331 (`sv_operand_range(s, ix, ...)`, `k < lo || k > hi`); the range is the one in scope at the read, which is where `sv_strnlen_var` is called from.
4. lines 4333-4336.
5. line 4333.

**Tried.**  (2, 3) var_route4.c: a joining predecessor storing 4 or 0 next to one storing strlen's result, with `n == 5` / `n == 0` tested before the read: load kept, outputs right. Lines 4330-4331 ran there and decided "not provable" both times.

**Open.**  The constant case never produced 1 in a C program: the loaded index had no range. Not seen to be wrong.

## `sv_strnlen_var`

- hash: 90c356283c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when every write of the VAR that can reach its read at VDEF is the last one on its way, has nothing written after it, and is accepted by `sv_strnlen_write`.

**Needs.**
1. `vw` lists every write of the VAR (else the caller passes NULL).
2. In VDEF's block: the write chosen is the last one before VDEF.
3. Nothing is written between that write and VDEF.
4. Walking up: a block with no VAR write has nothing written in [start, end), and is left through its only predecessor.
5. At a join: every predecessor holds a write, nothing is written after it up to the block's end, and the write is accepted.
6. A predecessor that is the block itself (self-loop) only counts writes after VDEF.
7. Step bound returns 0.

**Checked by.**
1. `vrp.c: sv_load_var_writes` (4020-4034; -2 for addressed, volatile, too many).
2. line 4352 (`vw[k] < end`, `vw[k] > last`).
3. line 4355.
4. lines 4356, 4358-4362.
5. lines 4370-4372.
6. line 4352 on the first pass (end = VDEF) means any write before VDEF returned at 4355; a self-loop predecessor's writes are then all after VDEF.
7. line 4377.

**Tried.**  (5) var_route3.c v5, v6, v7: a write to the string, then the VAR store, then the read in a joining predecessor; a VAR re-written with an index inside the loop. Load kept. (6) not reached: no program produced a self-loop predecessor with the VAR store.

**Open.**  Lines 4356-4362 (walk up a single-predecessor chain to the store) never ran: in every C shape the VAR load sat in the block of the stores.

## `sv_try_fold_below`

- hash: 39898daccc
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Decides an unsigned CMP + JUMPIF that `sv_prove_below` can settle (x <u k or x <=u k, either operand order), turns the JUMPIF into a JUMP or removes both, and drops the compare's uses.

**Needs.**
1. `jmp_idx` is the next real instruction after `cmp_idx` and is a JUMPIF; nothing between reads the flags.
2. The compare is a plain, non-volatile, non-barrel-shifted CMP of two int32 operands.
3. The token is a valid unsigned one and the swap maps ULT<->UGT, ULE<->UGE.
4. `sv_prove_below(x, k, 1)` means x <u k and `(x, k, 0)` means x <=u k, for values at this point.
5. ULT / UGE proven -> taken; ULE / UGT refuted -> taken; verdicts as lines 4471, 4476.
6. No instruction after the JUMPIF reads the compare's flags.
7. The commit keeps the CFG and the phis of the dead edge consistent; the compare's uses are dropped for both operands.

**Checked by.**
1. `vrp.c: sv_visit` 4572-4592 (skips NOPs, `op2 == TCCIR_OP_JUMPIF`).
2. lines 4457-4458, 4461-4462.
3. line 4457 (`tok < 0`), line 4467 `vrp_swap_cmp_tok`.
4. `vrp.c: sv_prove_below` (not in this group): same value, 0 <=u y, ranges, decreasing loop variable, phi, VAR, +/- 1 with non-zero guard.
5. lines 4468-4476.
6. line 4458 (`sv_next_reads_flags(ir, jmp_idx)`).
7. `vrp.c: sv_commit_jumpif` 2562-2574 with `branch.c: ssa_drop_phi_edge`; lines 4482-4483.

**Tried.**  below_sum.c, below_dirname.c, below_nested.c: `i = len - 1; i < len` with len tested non-zero, two nested decreasing loops, `while (i-- > 0)`, `do ... while (i-- > 0)`, and inside the loop `i > len` (refuted) and `i >= len` (refuted). All three levels agree; lines 4470-4476 and 4481-4484 ran. phi_edge32/64.c: compares on joined values, not folded.

**Open.**  (6) only the instruction after the JUMPIF is checked, not the jump target: a SETIF/SELECT in the target block reading this CMP's flags across the edge would be missed. No way found to make the IR have one. (7) the stale-record window of `sv_record_phi_edges` below starts with this commit.

## `sv_record_phi_edges`

- hash: 501454d6de
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  At the end of block P, under P's facts and the edge's own condition, stores the int32 and int64 range of every operand that P feeds into a successor's phi.

**Needs.**
1. Called at the end of P's scope, before the walk leaves it.
2. The edge condition is applied for the edge P -> B only, and undone afterwards.
3. The int32 record is only for a non-64 phi with a resolvable range; the int64 record only for a 64 phi.
4. A record is read for the same (phi, operand) it was written for.
5. The facts in scope at P's end hold on every execution of the edge.

**Checked by.**
1. `vrp.c: sv_visit` 4619 (after the block's instructions).
2. line 4503 `sv_apply_edge(s, pred, b)`, line 4529 `sv_reset(s, wm)` (4502).
3. lines 4513-4514, 4521-4522.
4. NOTHING: `phi_off[dest] + k` with k the operand's position; `branch.c: ssa_drop_phi_edge` shifts operands down when an edge dies (in `sv_commit_jumpif` during this same walk) and no record moves with them.
5. dominator walk; P's scope is left after the call.

**Tried.**  (4) needs: a phi with a later operand's predecessor visited, then an earlier operand's edge killed inside a block visited after it, then the join visited. `gvn.c: opt_ssa_domwalk` visits children in block order and the phi's operands follow the CFG's predecessor order (`cfg.c: cfg_build_edges`, instruction order), so the killed edge's block comes before the later operand's block in both orders; phi_edge32.c g3 (four predecessors, one edge dead by a test) stayed right. Not shown wrong, not shown impossible.

**Open.**  (4) as above. Line 4511 (no record for an operand) never ran.

## `sv_phi_edges_init`

- hash: fe3eaeb6eb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Allocates one edge record per phi operand and, per phi destination slot, the offset of its first one.

**Needs.**  none beyond the types: no phis -> `phi_off` stays NULL and every lookup answers "no record"; a destination without a slot keeps -1; two phis on one destination vreg would share an offset (SSA does not make one).

**Checked by.**  lines 4537, 4543-4544, 4552-4555.

**Tried.**  phi_edge32.c, phi_edge64.c, below_sum.c: ran to the end, allocation and offsets used by 29 of the 29 lines of `sv_record_phi_edges`' loop.

**Open.**  Nothing.

## `sv_try_fold_iv_bound`

- hash: 92f6b0d5b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Folds a CMP+JUMPIF of a +1 induction phi x against its loop bound Y (or a constant >= a constant Y), when
every edge into the header is taken only with the incoming value below Y.

**Needs.**
1. x has one definition, the header phi, with exactly one entry edge and one back edge.
2. The back value is x + 1 (32-bit, plain 1, no shift).
3. The back edge is taken only under next < Y (signed or unsigned), with a compare of this trip's value.
4. Y is one value for the whole loop execution.
5. The entry edge implies init < Y, with the same signedness and the same Y.
6. For signed guards, init >= 0.
7. The folded compare's K is Y, or K >= Y both signed and unsigned.
8. The verdict matches the signedness of the guards.
9. No other instruction reads the flags of the removed CMP.
10. Equality and ranges taken from the current block's ranges also hold on the entry edge.
11. The removed edge's phi operands and the operand uses are updated.

**Checked by.**
1. 3723, 3727, 3736-3741.
2. 3750, 3753-3758, 3760.
3. 3769-3771; sv_edge_cmp_v 3659-3687; 3768 any_trip switches off range equality.
4. 3773 -> sv_loop_invariant. Doubtful for a TEMP: sv_slot 203 tests def_count > 1, not def_total, and 3642 takes the
   phi block. A phi def plus an in-place re-def inside the loop would pass. No such TEMP was produced.
5. 3776-3787.
6. 3790.
7. 3796-3799.
8. 3803-3819.
9. 3704 -> sv_next_reads_flags. It tests only the first non-NOP instruction after the JUMPIF; a later or jump-target
   reader: NOTHING.
10. NOTHING explicit. Argument only: the values are SSA temps, stable parameters or constants (rests on 4).
11. 3822-3824.

**Tried.**
- 4: bound rewritten inside the inner loop and carried by an outer loop (b.c g1, f.c n1); parameter decremented after y = p + 1 (b.c g2): same.
- 10: bound known only through a dominating `y == 40` (f.c n3, n4): same.
- 9: no program aimed at a second flag reader.
- 3, 5, 6, 8: continue, i += k in the body, do-while with a bad start, unsigned bounds above INT_MAX, x used after the loop
  (a.c, c.c, e.c, f.c, h.c, j.c): same.

**Open.**
- Weak coverage of the rewrite: the verdict lines ran only for part of e.c and j.c (symbolic Y). The constant-start,
  no-entry-guard comparison (3786-3787) and the constant-K test (3798) never ran.
- Whether a phi-plus-in-place-def TEMP can exist when ssa:vrp runs (condition 4).

## `sv_try_fold_mask_identity`

- hash: 5064a31944
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Rewrites AND/OR with an immediate, or a bit-0 SBFX/UBFX, into `dest <- src1` when the known range (32-bit) or known sign (64-bit) of src1 shows the op changes nothing; returns 1 if it rewrote.

**Needs.**
1. The range or sign64 of src1's slot holds for the value read at this instruction (no later write, including asm outputs and param assignment).
2. The fact holds on every path to this block (edge refinement only where the edge is the sole entry).
3. src2 is a plain constant with no barrel shift, and dest is a register, not a store.
4. A copy of src1 has the same width and extension as the op's result (AND/OR: both INT32 or both INT64; BFX: same btype and signedness).
5. AND/OR 32-bit: every value of [lo,hi] has the bits the mask would clear already 0 (AND), or would set already 1 (OR).
6. 64-bit: AND only drops bit 63 of x >= 0 or nothing; OR only sets bit 63 of x < 0.
7. BFX: lsb 0, no high-half form, width 1..31, [lo,hi] inside the field's signed or unsigned span.
8. The [lo,hi] of a narrow value is its extended value, not the untruncated source of the write.
9. Nothing reads other effects of the op (flags) that ASSIGN would not produce.

**Checked by.**
1. vrp.c: sv_slot 203 (multi-def TEMP), 210 (param), 217 (VAR); stability computed at 4721 and 4732, which count ASM_OUTPUT dests. Dominance of a stable VAR's single write over its reads is only claimed (214).
2. vrp.c: sv_enter (bb->num_preds == 1 and pred == idom); the rest relies on sv_seed_phis, not reviewed.
3. 2211, 2216
4. 2218, 2241-2242, 2252
5. 2253 with sv_range_known_bits 2187-2197; 2255. The int32 domain of lo/hi is enforced by sv_set.
6. 2226-2227
7. 2241, 2244-2246
8. NOTHING in this function or in sv_seed_assign (it copies the source range whatever dest.btype is); relies on the front end truncating before a narrow write.
9. NOTHING

**Tried.**
8. n1.c (constants and bounded ints into signed char/short), v1.c (union, bit-fields), w1.c (`p += y` on a stack signed char param), p1.c (narrow loads): same.
9. No dedicated program; the AND/OR/BFX rewrites in m1.c, p1.c, s1.c, v1.c: same.
1. (extra) a1.c, a2.c (asm output overwrites a bounded param or VAR), w1.c (stack params reassigned): same. These stop before the rewrite, as they should.
2. (extra) g1.c (asm goto into a refined block): same, also stops before the rewrite.
5-7. s1.c (BFX range edges), m1.c (mask edges, unsigned high ranges), q1.c (64-bit sign masks): same.

**Open.**
- a3.c gives "o0" (confirmed at -O0 and -O1: `4294967291`, hosts `9223372036854775803`): the 64-bit asm operand loses its high word, already docs/bugs/asm-input-int64-register-value-loses-high-word.md; so the asm overwrite of a 64-bit value with known sign is not judged.
- Line 2212 (barrel shift) and 2243 (BFX rejection return) never ran.
- The range producers (sv_seed_*, phi and loop induction, edge refinement) were read only partly; their soundness is assumed.
- Condition 1 for a VAR written once inside a loop: argued that breaking it needs an uninitialized read; no program run.

## `sv64_eval`

- hash: ec4cf0a750
- status: draft
- report: vrp-mul-in-64bit-expansion-becomes-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Computes the unsigned 64-bit range [rlo,rhi] a def produces from its operands' current ranges, or returns 0 for "unknown".

**Needs.**
1. The op is really a 64-bit op on 64-bit operands (dest INT64 is the caller's check; src btype is checked per case).
2. A range for each operand is sound (immediate plain, slot single-def, stable).
3. 32-bit sources widened (ASSIGN/ZEXT/UMULL/PACK64/shift counts) have the range sv64_src32 claims.
4. No unsigned overflow in ADD/MUL/SHL; SUB has no wrap (alo>=bhi or a dominating a>=u b).
5. SHR/SAR/UDIV/UMOD bounds are monotone and the count is within [0,63].
6. The dominating compare in SUB is on the same 64-bit values, with no redefinition between.
7. Barrel-shifted instructions are skipped.

**Checked by.**
1. NOTHING for the dest (caller sv64_dest_slot: 1027); src btype by sv64_operand 638.
2. 638-647, sv64_slot 583-590 (def_total).
3. NOTHING: sv64_src32 AND case (vrp.c:709) reads a register operand as constant 0 -> [0,0]: the cause of vrp-mul-in-64bit-expansion-becomes-zero.md (a scratch build with `irop_is_plain_imm(d2)` added at 709/717 restores both that report's code and out/b1.c).
4. 889, 897, 904, 912, 935.
5. 912, 918, 922-923, 947, 953.
6. 806-811 (sv_same_operand by vreg + flags); stability by sv_slot.
7. 825.

**Tried.**
- (u64)(x & y) with register y, compared to 0 (out/b1.c): hit, wrong code at O1/O2/Os (TCC_DISABLE_PASS=ssa:vrp fixes it); same cause as vrp-mul-in-64bit-expansion-becomes-zero.md.
- the same widened value into +, /, | consumers (out/a1.c, a2.c, b2.c): same/missed, the range was not used by a fold.
- (u64)(unsigned)(signed char)x after x<=300 (out/c1.c): missed, ASSIGN-truncation path of sv64_src32 (line 693) not reached; unverified.

**Open.**
- sv64_src32 ASSIGN case (693) takes d1's range without checking the dest is narrower: an int8/16 dest could truncate; not reached by my programs.
- SUB's dominating-uge (804-811) with 64-bit compares lowered in halves was not tried.
- Earlier local-model card not read.

## `sv_apply_edge`

- hash: 51318a33de
- status: draft
- report: vrp-edge-deref-compare-pins-pointer-phi.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  On entering `block` from its sole dominating predecessor `pred`, it refines the 32-bit and 64-bit ranges (and the phi source) by the condition of pred's CMP/TEST_ZERO + JUMPIF, negated when `block` is the fall-through.

**Needs.**
1. pred ends in JUMPIF directly preceded by a CMP/TEST_ZERO (no flag writer between).
2. `block` is exactly one of the two edges (target xor fall-through); hidden entries do not exist.
3. The token is negated correctly for the fall-through, and swapped for `CMP #c,x`.
4. The compared operand is a plain read of the tracked slot, not a deref or a narrower view of it.
5. The interval for token and c is exact (unsigned tokens only when the signed interval is the same set).
6. Any fact set for a vreg is about the value that vreg holds when compared (one def; no deref).
7. Phi back-propagation only for a value that is the phi vreg itself, not a pointer to the compared value.
8. AND-test facts (sv_enter_and_test): bit m of k is x's sign for x's range.
9. Pair refinement (sv_refine_pair) is sound for signed and unsigned order over non-negative ranges.

**Checked by.**
1. 3019-3030 (last real instruction before term, must be CMP/TEST_ZERO).
2. 3037-3042 (the caller, line 3118, requires one pred that is the idom).
3. 3044-3046, 3060.
4. NOTHING for a narrow-typed view (a1.c f1-f4 never reached the narrow path: a plain int test only); deref: NOTHING.
5. 3063 via sv_interval_for (159-160).
6. NOTHING (cmp.xvr is the pointer vreg for a deref operand).
7. NOTHING: 3106-3108 does not look at cmp.x.is_lval.
8. 2956 (sv_enter_and_test).
9. 2986-2998 (sv_refine_pair; a3.c reached only part).

**Tried.**
- a2.c: `*p == 5` with p a phi of (q, NULL), then `(uintptr_t)q > 100` / `== 5`: HIT at -O1/-O2/-Os, ssa:vrp (condition 6/7).
- a1.c: `(unsigned char)x < 5` then `x < 5`, `== 5`, signed char, unsigned short: same (48 of 65 lines ran; not 3061, 3069, 3073, 3080-3086, 3108).
- a3.c: narrow and unsigned register pair compares (g1-g4): same (29 of 65 lines, the interval path 3060-3100 not reached).

**Open.**  The interval/nonzero path 3060-3100 ran only partly (a1.c; 3061, 3069, 3073, 3080-3086 never ran) and the 64-bit path was not shown to be reached. Narrow-view compares of a wider slot not shown either way (the front end seems to insert the truncation as a separate op). Hidden entries (computed goto into a block) not tried; only 3 programs run. Weak: one bug found, the rest hardly ran. Earlier card not read.

## `sv_strnlen_zero`

- hash: d8683d4863
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For a byte LOAD_INDEXED `base[i]` (scale 0), returns 1 when `i` is provably the result of `strnlen(base, m)` taken under `r != m` / `r <u m` (or of `strlen(base)`), with no write since, so the byte read is 0; the caller then sets the loaded range to [0,0].

**Needs.**
1. The load is a non-volatile byte load with a plain 32-bit vreg index and scale 0 (nothing is misread as another access).
2. The index vreg is the result of the strnlen/strlen call (past copies), single-defined, and the call's first argument has the same value as the load's base.
3. No memory write between the call and the load, on every path.
4. Every path from the call to the load is the one walked: each block on it has exactly one predecessor, with no hidden entry (computed goto, switch case, setjmp).
5. For strnlen, an edge on the path is taken only under `r != m` or `r <u m`, and the compared `m` is the call's `m` at the call (not changed since).
6. The var path (`sv_strnlen_var`): every write that can reach the read stores a strnlen result or a constant the index cannot be, and nothing is written after it.
7. The phi path: every phi operand is a constant k the index cannot be here, or a strnlen result meeting 2-5 on its own edge; the phi is not a loop phi.
8. Width and signedness: the constants are read as int32, and the compare operands are 32-bit.

**Checked by.**
1. vrp.c 4390-4392.
2. vrp.c 4296, 4310 (sv_strnlen_of); vrp.c 3848 (sv_def_past_copies, single def).
3. vrp.c 4275 and 4276 (sv_writes_in over each block, including from_idx+1).
4. vrp.c 4276 (`num_preds != 1`). Whether the CFG lists a computed-goto, switch or setjmp entry as a predecessor is NOTHING here; it rests on the CFG builder.
5. vrp.c 4281-4283 for the compare. That `m` is unchanged between the call and the compare rests on sv_same_value (3610-3617), which equals only the same vreg or a pure same-def; I did not find a counterexample, but nothing in this function checks it.
6. vrp.c 4355, 4372, 4331.
7. vrp.c 4412, 4428-4433, 4435-4444.
8. vrp.c 4392, 4431 (sv_read_const32), 4391, 3675.

**Tried.**
- a1.c: `m` reassigned between strnlen and the `n != m` / `n < m` compare (int and size_t): same.
- a2.c, c1.c: jumps into the guarded block from outside (computed goto, switch case, goto) after strnlen: same. The guarded block was entered with a second predecessor in c1; the computed-goto programs keep `n` in memory, so the first guard rejects them (b1.c: missed).
- a3.c: store to `s[n]` before the load, n reassigned to m on one path, loop that reassigns n: same.
- b3.c: phi paths (`c ? strnlen : 0`, `i = k`, `i = 1`, `i = 0` after strnlen, aliasing store between): same.
- Not one program checked that the fold fired; verdicts compare outputs only.

**Open.**  Weak: most programs ended at lines 4398-4405 and few reached the phi loop (4420-4447) with a strnlen operand. Hidden entries into a single-predecessor block were not tested where the index stays a TEMP (computed goto forces the index into memory, asm goto and setjmp were not tried). Nothing was run on the strlen (kind 2) path with phi operands, nor on the `ULT` edge with `m` an immediate.

## `ssa_opt_vrp`

- hash: a1917ba613
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the dominator-scoped value-range pass: it sets up per-slot write and address-taken facts, builds the 64-bit base ranges, then walks the dominator tree, folds what the ranges prove and prunes the phi operands of the blocks it stranded.

**Needs.**
1. A PARAM slot is tracked only if nothing writes it and nothing takes its address (including a volatile PARAM and a store through an lval dest).
2. A VAR slot is tracked only if it has exactly one write, no address-taken LEA and is not volatile. Every write is counted, including partial and lval writes.
3. A TEMP slot is tracked only with one definition in total (instructions plus phi), for the 32-bit and the 64-bit tier.
4. A 64-bit base range holds for every execution of the def: loop phis get none, and every operand range is itself global.
5. Each 64-bit op's range arithmetic does not wrap (ADD, SUB, MUL, SHL).
6. A narrow operand widened to 64 bits is read at its own width and signedness (ZEXT, ASSIGN, the sv64_src32 def shapes).
7. The SUB guard (`sv64_dominating_uge`) proves a >=u b on every path to the SUB, on operands whose values cannot change in between.
8. A branch fold leaves no stale phi operand in the blocks it stranded.

**Checked by.**
1. 4697 (non-lval dest), 4721 (`param_stable`), 4684 (LEA). A volatile PARAM is not checked: NOTHING (it is unobservable from a program, since nothing but the function writes it).
2. 4699-4700 (count), 4732 (`var_stable`), 4730-4731 (volatile), 4686 (LEA).
3. vrp.c:202-204 (`sv_slot`), vrp.c:589 (`sv64_slot`, `ssa_opt_def_total`).
4. 1035 (`sv64_phi_hull` refuses loop phis), 1080-1107 (rounds only narrow, 8 rounds).
5. 889 (ADD), 897 (SUB), 912 (SHL), 935 (MUL).
6. 841-860 and 657-668: the first check is on the source btype. The destination narrowing of an ASSIGN (a signed char dest) is not checked in sv64_src32: NOTHING, but attacked.
7. 789 (single pred from idom), 806-811 (same operands), 904. The operands must be stable slots, since `ha` needs a range.
8. 4766 (`ssa_opt_prune_unreachable_phis`).

**Tried.**
- out/a1.c, a2.c: narrow signed/unsigned char and short widened to 64 bits, with ranges that a destination truncation would break. Same.
- out/b1.c: an address-taken param, a loop-carried VAR written once, an address-taken VAR in a loop, a volatile local. Same.
- out/b2.c, c1.c, c2.c, d1.c: 64-bit ADD, SUB (with and without the guard), MUL, UMULL, SHL, SHR, SAR, AND, OR, XOR, UDIV, UMOD, PACK64, SELECT and non-loop phi hulls, each at the edge of its overflow condition. Same.

**Open.**  Weak: the code hardly ran. In every program the VAR bookkeeping (lines 4703-4712, 4726-4739) ran not at all or only in part, because locals are mostly promoted to TEMPs. I did not reach the 32-bit tier (sv_visit and its helpers, about 4000 lines), the loop-phi proofs or the branch folds. The two open reports (cfg-entry-loop-header-misses-phi.md, vrp-mul-in-64bit-expansion-becomes-zero.md) were not reproduced. I did not read the earlier card.

## `sv_try_fold_sext64`

- hash: c476f84dc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites `SAR (SHL (ZEXT x),32),32` on 64-bit values into a copy of the ZEXT result when that result's range is known non-negative.

**Needs.**  1. src1 of the SAR is the single-def result of an SHL by 32 whose src1 is the single-def result of a ZEXT (no fused shifts).
2. The ZEXT result y is non-negative as a 64-bit value and below 2^31 (so the sign extension of its low word is y).
3. y's slot range describes y itself, not a narrower read of it.

**Checked by.**  1. 2498-2516 (op, barrel, btype, imm 32, sv_value_vr single-def, def_instr ops).
2. 2518 `valid && lo >= 0`; the range is seeded only at the ZEXT def from a non-negative int32 source (vrp.c 2334) so hi <= INT32_MAX. Note hi is never tested here; it relies on that seeding.
3. NOTHING beyond sv_slot / sv_operand_slot discipline (slot ranges of 64-bit vregs are only written by the ZEXT seed and by int32-typed edge refinement).

**Tried.**  d1.c: nine fold shapes (i>=0, (int)i>3, i in (0x7ffffff0,0xF0000000), a+b of positives, masked+1) fired lines 2520-2521, same. a1/a2/b1: long long compares against constants and int-typed low-word compares of the 64-bit vreg did not seed a range (fold stops at 2518) or are not shared vregs. c1: ARM never emits the SHL/SAR sign-extension of an int subscript (LP64 only), so the real producer pattern is x86_64-only.

**Open.**  Whether an int32-typed edge compare on the low word of a 64-bit ZEXT vreg can ever seed ranges[y] with a range that omits values >= 2^31 (would make the fold wrong); on ARM the compare reads a truncated temp. x86_64-tcc path not exercised.

## `sv_range_verdict64`

- hash: f8703266b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Decides `x tok c` for a 64-bit x with non-negative int32-domain range [lo,hi] against any 64-bit constant c; 1 always, 0 never, -1 unknown.

**Needs.**  1. lo >= 0 and hi <= INT64_MAX so signed and unsigned order agree on the range.
2. The range describes the 64-bit x.
3. c is compared at 64-bit width in both signed and unsigned order.

**Checked by.**  1. 2529 `lo < 0 -> -1`; hi >= lo is the range invariant.
2. NOTHING here: caller sv_cmp_verdict 2653-2656 passes the int32-tier slot range of a 64-bit x. That range is seeded by ZEXT of a non-negative int32 (2334), by UBFX of a 64-bit dest (sv_seed_bfx 2096-2110: [0, 2^w-1], a zero-extended field), and copied through ASSIGN. Rework: the UBFX seed is what reaches this function, because sv64_eval (820ff) has no UBFX case and sv64_cmp_verdict returns -2.
3. 2531 and the unsigned cases use uint64_t uc; each case checked by hand (EQ/NE c outside [lo,hi], LT/LE/GT/GE vs endpoints, unsigned the same since all values < 2^63).

**Tried.**  Case analysis by hand for all ten tokens including negative c (as unsigned huge). d1, opus_k1.c f4/f5 (ZEXT of int compared with 64-bit constants) and rework rw1.c (a long long parameter range-checked by 32-bit-sized constants) did not run it: sv64_cmp_verdict decides ZEXT first, and the int32 tier does not refine a 64-bit x on edges, because sv_read_const32 (113) refuses INT64 immediates. Rework rw2.c g1 and rw3.c h1/h2 ran it: an `unsigned long long` bit-field `a:5` / `c:19` read as `T1 <- P0 UBFX #160` (64-bit dest), then compared with 64-bit constants (2^32+5 ==, > 2^32, <= 0xfffffffff, >= 2^32, signed < / >= 5e9, != -5e9, > -2^32). Result: same, and the -O1 IR after ssa:vrp shows all four h1 compares folded correctly. The judge counts 5 of 16 lines (2529-2532 and one case line; the instrumented build credits only 2537 among the switch arms, so per-token counts are not reliable).

**Open.**  lo < 0 (2530) not run: SBFX on a 64-bit dest would give one, and the function then gives up (safe).

## `sv_drop_cmp_use`

- hash: 2dfc6207cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes a folded CMP's use record from a vreg's use list (no-op for negative vreg or non-TEMP).

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing needed

**Open.**  nothing

## `sv_next_reads_flags`

- hash: 75a87d134f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reports whether the next non-NOP instruction after idx is a SETIF/SELECT/JUMPIF, i.e. whether another reader would be left with the CMP's flags removed.

**Needs.**  1. No flag reader of the folded CMP remains after the one being folded.
2. The scan is linear in instruction order, not along CFG edges.

**Checked by.**  1. 2593-2597 checks only the immediately next non-NOP instruction; a flag reader after an intervening non-reader (CMP; SELECT; ADD; SETIF) is NOTHING-guarded. The IR generator emits one CMP per compare so no such shape was produced.
2. Callers fold only when the reader directly follows the CMP (sv_visit j = next non-NOP).

**Tried.**  e1.c: three shapes (two SETIF, two SELECT, SETIF then JUMPIF with an ADD between) with ranges deciding one compare but not the other; frontend emitted a CMP per compare, no difference.

**Open.**  Whether a CMP-merging pass can leave `CMP; reader; non-reader; reader`; not found. Last-instruction-of-block case (line 2594) not examined.

## `sv_try_fold_jumpif`

- hash: 6243c2a64d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds CMP/TEST_ZERO;JUMPIF to JUMP or NOPs when sv_cmp_verdict decides it and no flag reader follows.

**Needs.**  1. The verdict is exact for the tok of this JUMPIF.
2. No other reader needs the CMP's flags.
3. The dead edge's phi operands are dropped.
4. The CMP's use records are dropped.

**Checked by.**  1. sv_cmp_verdict (2704); verdict < 0 rejected.
2. sv_next_reads_flags (2705), next-instruction only.
3. sv_commit_jumpif 2567-2575.
4. 2709-2710.

**Tried.**  h2.c, i1.c, m1.c, e1.c all pass through (7 of 11 lines, then 11 of 11 in m1) with no difference; computed-goto entry in h2.c same.

**Open.**  Hidden entry edges are guarded in the cfg builder and sv_enter, not here.

## `sv_same_operand`

- hash: 2f4800a8c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: both operands name the same vreg with identical lval/sym/llocal/local flags (no is_unsigned or btype comparison).

**Needs.**  1. Equal vreg and identical addressing.
2. For a true answer the caller treats the compare as x vs x.

**Checked by.**  1. 2717-2719.
2. btype is not compared: two reads of the same vreg at different widths compare as equal (callers read the same btype of one slot in practice).

**Tried.**  Ran in a1-a2, d1, m1, e1, h2 (3 of 4 / 4 of 4 lines) with no difference; no program with different-width reads of one vreg built.

**Open.**  A same-vreg pair with INT32 and INT8 btype was not attempted.

## `sv_try_fold_setif`

- hash: d2339e4f2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites a CMP;SETIF whose verdict is decided into an ASSIGN of the constant and NOPs the CMP.

**Needs.**  1. v is the exact value of the SETIF condition.
2. No other reader of the CMP's flags.
3. dest operand and use lists remain consistent.

**Checked by.**  1. sv_cmp_verdict 2804.
2. sv_next_reads_flags 2805 (next instruction only).
3. 2808-2815 reinstalls dest, drops uses.

**Tried.**  e1.c f() 16 of 16 lines ran; same.

**Open.**  Same flag-reader-distance caveat as sv_next_reads_flags.

## `sv_minmax_arm`

- hash: c2c9f51cda
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For CMP a,b ; SELECT whose arms are a and b with a<=b (or b<=a) known, returns the condition value that picks the arm the strict case would pick, or -1.

**Needs.**  1. The select arms are exactly the two compared vregs (in either order), both single-def int32.
2. A relation a<=b (signed, or unsigned for unsigned tok) holds at this block; on equality both arms hold the same value.
3. tok evaluates to a definite value on a strict a<b with non-negative stand-ins.
4. The CMP is neither volatile nor shifted.

**Checked by.**  1. 2829-2834.
2. 2837-2852: unsigned tok needs non-negative ranges or a ULE relation; signed uses ranges, LE rel or sym query. NOTHING for the sv_sym_query meaning of c=0 beyond its own contract.
3. 2854 evaluate_compare_condition(0,1,tok) / (1,0,tok).
4. 2826-2827.

**Tried.**  m1.c: mn, mx (unsigned), eqc (== with a<=b by range), le_rel, ule_rel, mix (signed relation but unsigned tok: rejected), ne_rel; 25 of 29 lines, all same.

**Open.**  sv_sym_query soundness belongs to another function; EQ/NE toks with u==b,w==a were reasoned (equal arms) but not run separately.

## `sv_try_fold_select`

- hash: 13ae838cc4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites a CMP;SELECT to an ASSIGN of the chosen arm when the compare is decided or the min/max reasoning applies.

**Needs.**  1. v is the exact selector of the arm (1 -> src1).
2. No other flag reader.
3. Dropped arm's use is removed; chosen operand carried.

**Checked by.**  1. 2872-2874.
2. 2875 (next instruction only).
3. 2878-2888.

**Tried.**  e1.c g() and m1.c: 21 of 21 lines; same.

**Open.**  nothing

## `sv_refine_pair`

- hash: de3d8d7ad7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Narrows each side's range of an int32 register-register compare that holds on the entered edge (LT/LE/ULT/ULE/EQ after GT/GE swap).

**Needs.**  1. Both operands int32, non-volatile, no barrel shift (caller 3049).
2. The bound arithmetic cannot overflow int64 and result bounds fit int32.
3. Unsigned cases need b non-negative range.
4. NE/other toks ignored.

**Checked by.**  1. 2969 and caller 3049-3050.
2. 2986 (bhi-d >= INT32_MIN), 2988 (alo+d <= INT32_MAX), 2995-2997.
3. 2995-2997 `blo >= 0`.
4. switch has no default effect.

**Tried.**  m1.c, d1.c, i1.c, e1.c exercised 12 to 25 of 30 lines (LT/LE, ULT paths; EQ lines 3000-3005 ran in m1.c only); no difference.

**Open.**  ULE/ULT with a-range ordering when alo<0 at 2997 guarded by alo>=0; lines 2987-2989 and 2996-2998 not run together with EQ.

## `sv_enter`

- hash: a67ad0e53a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  On entering a block whose only predecessor is its idom (and not itself), applies that predecessor's branch-edge condition.

**Needs.**  1. Every way into the block passes through that edge (no hidden entry: address-taken label, asm goto, setjmp).
2. The pred's last real instructions are the CMP;JUMPIF of the condition.

**Checked by.**  1. 3118 uses num_preds==1 and idom; hidden entries are the CFG builder's job (computed-goto/asm-goto edges); NOTHING in this function.
2. sv_apply_edge 3019-3030.

**Tried.**  h2.c: address-taken label L inside `if (x>5)` entered via goto *g_tbl[0] with x<=5, same on every level.

**Open.**  setjmp re-entry and asm goto not tried.

## `sv_sar_bound`

- hash: 82c0f7cb10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The bound x must keep so that x>>k keeps `bound`: bound*2^k for lower bound, bound*2^k+2^k-1 for upper.

**Needs.**  1. k in [0,31] and bound fits int32 so the products stay in int64.
2. floor division semantics of arithmetic shift.

**Checked by.**  1. Callers: sv_ind_def 3226 (c in 0..31), sv_ind_src2 (amt 5 bits); sv_ind_vr checks int32 range before recursing (3251-3256).
2. Derived: x>>k >= b iff x >= b*2^k; x>>k <= b iff x <= b*2^k+2^k-1.

**Tried.**  i1.c: SAR fused and plain forms, positive and negative bounds, same.

**Open.**  nothing

## `sv_ind_imm`

- hash: ac5fdded9a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: constant c meets the bound (c>=bound for lower, c<=bound for upper).

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  opus_k1.c f2/f3 (loop value reset to a constant on one path: SELECT arm 7, ASSIGN 9) ran 2 of 2 lines; same (opus verification).

**Open.**  nothing

## `sv_ind_op`

- hash: 50069b4ad6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Proves an operand meets the loop bound: a plain int32 constant is compared, a register is recursed into sv_ind_vr.

**Needs.**  1. A constant is read as int32 and is plain (no sym/lval).
2. A register operand is a single-def int32 value read in full width.

**Checked by.**  1. 3155 irop_is_plain_imm + sv_read_const32 (rejects INT64).
2. 3156-3157 sv_value_vr and btype INT32.

**Tried.**  i1.c: 4 of 5 lines (register path); immediate path not reached.

**Open.**  nothing

## `sv_ind_src2`

- hash: 9bbcc3e809
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Proves src2 as q reads it (after a fused SHR #k or SAR #k) meets the bound; plain src2 goes to sv_ind_op.

**Needs.**  1. enc>>5 == 2 is SHR, 3 is SAR (barrel_shift.c 149-150); other shift kinds fail.
2. SHR of an int32 reads in [0, 2^(32-k)-1] only for k>=1.
3. SAR scales the bound by sv_sar_bound.

**Checked by.**  1. 3167, 3169, 3171 else return 0.
2. 3167 `amt >= 1` and 3168.
3. 3170.

**Tried.**  i1.c: SAR fused path ran (3169-3170); SHR fused (3167-3168) not reached; same.

**Open.**  SHR fused path not run; reasoned only.

## `sv_seed_muldiv`

- hash: ddb838ca1b
- status: draft
- report: vrp-mul-in-64bit-expansion-becomes-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Seeds dest's range for x MUL/DIV/UDIV/UMOD/IMOD #k (UMOD [0,k-1], IMOD sign-aware [-(|k|-1),|k|-1], MUL scaled, DIV/UDIV by k>0 monotone).

**Needs.**  1. k is a plain 32-bit imm, read sign-extended
2. UMOD: k>0 (signed reading) so the unsigned bound is k-1
3. MUL: exact product of the range fits int32, so no wrap
4. DIV/UDIV: k>0; UDIV additionally x>=0
5. src1's range (when used) is true
6. the op is a 32-bit op (dest/src1 not 64-bit) for UMOD/IMOD, whose src1 type is not tested

**Checked by.**  1. 2033 (plain_imm, read_const32 rejects INT64). 2. 2037. 3. 2055. 4. 2061. 5. sv_operand_range 2242-2257. 6. NOTHING in this function (UMOD/IMOD never look at src1's type); 64-bit div/mod are libcalls, so no 64-bit UMOD/IMOD reaches it in my programs; MUL's 64-bit expansion is the open report.

**Tried.**  p2 a1,a2,b3,b6; p3 c1,c4,c9,d1-d8; p5 g2,g3 (64-bit / % * on widened values): all agree at every level. UMOD lines 2037-2039 ran in p2 only; IMOD lines 2043-2048 ran in p3 and p4 (2045, k == 0, never). The DIV/UDIV lines 2061-2063 ran in no program (verifier).

**Open.**  The 64-bit MUL expansion path is the open report vrp-mul-in-64bit-expansion-becomes-zero.md; not re-run.

## `sv_seed_orxor`

- hash: e701e0d569
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Seeds dest of x OR/XOR #k (x>=0, k>=0) into [max(x.lo,k) | 0, hull mask].

**Needs.**  1. k plain imm and k>=0
2. x range valid, xlo>=0
3. mask covers every bit of xhi|k (loop cannot overflow: xhi,k<=2^31-1, mask reaches 2^31 in int64)
4. x|k >= max(x,k) for non-negatives

**Checked by.**  1. 2070. 2. 2072. 3. 2075-2077 (int64 mask). 4. 2079 comment/arith: true for non-negative.

**Tried.**  p2 a3,a4 (OR/XOR on [0,40]) agree.

**Open.**  nothing

## `sv_seed_select`

- hash: 5fb5512474
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Seeds dest of SELECT a,b to the hull of both arms' ranges.

**Needs.**  1. both arms have ranges (int32/16/8)
2. dest is either arm (no third value)

**Checked by.**  1. 2088 (sv_operand_range, rejects 64-bit). 2. SELECT's meaning in tccir.h; not checked here.

**Tried.**  p2 a5 (select of range var and constant) agrees.

**Open.**  The case where SELECT arms are lvals/symbols is excluded by sv_operand_range.

## `sv_seed_bfx`

- hash: 2a7dedf8d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Seeds dest of UBFX/SBFX by its field width alone: UBFX [0,2^w-1], SBFX [-2^(w-1),2^(w-1)-1].

**Needs.**  1. src2 is an immediate encoding lsb|width<<5, width 0 means 8, as the codegen and fold_bfx_value decode it
2. width<32 (5-bit field, so always)
3. extra flag bits (UBFX_HI_HALF) above bit 9 do not change the width

**Checked by.**  1. 2098-2102 (same decode as fold.c:1304). 2. 2104. 3. (enc>>5)&0x1F masks them.

**Tried.**  p2 a6,a7 (UBFX/SBFX shapes) agree.

**Open.**  nothing

## `sv_seed_bitop`

- hash: 42d16d5633
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Seeds dest of x AND/SHL/SAR/SHR #k: AND [0,min(k,x.hi)], SHR bounded by 0xFFFFFFFF>>k and by source, SHL scaled when it fits int32, SAR shifts the source range.

**Needs.**  1. k is a 32-bit imm; AND needs k>=0; shifts k in 0..31
2. SHR: the 0xFFFFFFFF>>k bound only for a 32-bit op (is32)
3. SHR source tightening only when x.lo>=0
4. SHL: exact product fits int32
5. SAR: arithmetic shift is monotone
6. src1 range true

**Checked by.**  1. 2118,2124,2132. 2. 2139-2141. 3. 2143,2147. 4. 2164. 5. n/a (monotone). 6. sv_operand_slot/valid 2120-2121.

**Tried.**  p2 a6,a8,a9,b1,b2; p4 e1-e9; p5 g1,g4,g5 (64-bit SHR/SHL/AND of widened unsigned): all agree. 64-bit SHL/SAR with range-carrying src rely on a 64-bit vreg's slot range being true; not seen false.

**Open.**  SHL/SAR have no is32 test (SHR has): whether a 64-bit vreg can carry a 32-bit-domain range that is wrong after zero-extension is decided by sv_seed_assign/sv_seed_width, not in this group.

## `sv_seed_sar_width`

- hash: 301530f1f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Seeds dest of SAR #k (1..31) of an int32 to [INT32_MIN>>k, INT32_MAX>>k].

**Needs.**  1. k plain imm in 1..31
2. src1 and dest both INT32

**Checked by.**  1. 2176. 2. 2178.

**Tried.**  p2 a8 agrees.

**Open.**  nothing

## `sv_range_known_bits`

- hash: fde87e44d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Common leading-bit prefix of lo and hi as (ones, zeros) masks; 0 if the range straddles zero.

**Needs.**  1. lo,hi in int32 domain, lo<=hi
2. same sign so unsigned order = signed order
3. the prefix shift does not overflow when bit 31 differs (uint32 shift by 1 each step, ends at 0)

**Checked by.**  1. callers' ranges are int32 by sv_set. 2. 2187. 3. 2193-2194 shifts by 1 only.

**Tried.**  p2/p3 exercise it (11 of 11 lines); no difference.

**Open.**  Its callers (outside the group) not reviewed.

## `sv_seed_midpoint`

- hash: e0a19f391b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Seeds dest of a recognised midpoint of x<=y into [x.lo, y.hi - strict].

**Needs.**  1. sv_midpoint proved x<=y (signed, no wrap, -fwrapv off) and strict only when rounding down
2. ranges of x and y are true at this point
3. a missing range side widens to INT32 bounds (lo<=hi checked)
4. at least one side known

**Checked by.**  1. sv_midpoint/sv_is_span via sv_nsw and sv_rel_at (outside the group). 2. sv_resolve_range. 3. 2272-2273. 4. 2273.

**Tried.**  p3 c5-c8 (four midpoint shapes) and p1 (relation from an unsigned compare is not taken as signed LT) agree.

**Open.**  The relation machinery (sv_rel_at, sv_nsw) is outside the group.

## `sv_drop_use`

- hash: 6f7e2622b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Removes instruction idx from the use list of op's vreg, unless op is an immediate or symbol.

**Needs.**  trivial: types only; a vreg without info is skipped.

**Checked by.**  none beyond the types

**Tried.**  ran in p2-p5 (6 of 6 lines, via sv_rewrite_to_copy): same

**Open.**  nothing

## `sv_rewrite_to_copy`

- hash: 008dd13a4a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Turns instruction idx into `dest <- src1` with use lists updated and a fresh orig_index if it had a barrel shift.

**Needs.**  1. old src1/src2 uses dropped, new src1 use added
2. a barrel shift annotation is not inherited by the ASSIGN
3. dest keeps its type/flags
4. src1 is a value legal for an ASSIGN of dest's type (callers check INT32)

**Checked by.**  1. 2362-2365, 2372-2376. 2. 2366-2367. 3. 2361,2371. 4. callers vrp.c: sv_try_fold_* (INT32 checks).

**Tried.**  p2-p4 ran all 19 lines; results agree.

**Open.**  A src1 immediate that is a symbol ref is not added as a use (irop_is_immediate false for sym, so it takes the vinfo path with sym vreg -1: ssa_opt_vinfo presumably rejects it).

## `sv_plain_int32_def`

- hash: de7302028f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when q's dest is a plain INT32 register value with no volatile access.

**Needs.**  trivial: a 'no' is always safe.

**Checked by.**  none beyond the types

**Tried.**  ran in p1-p5 (4 of 4 lines): same

**Open.**  nothing

## `sv_try_fold_zero_operand`

- hash: 4745008943
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites d <- x ADD/SUB/OR/XOR y to d <- x when y (after its barrel shift) is always 0.

**Needs.**  1. dest plain int32 def
2. src1 is a non-lval INT32 value, src2 not an immediate
3. src2's range after a fused shift is exactly [0,0]
4. x+0, x-0, x|0, x^0 are x (not 0-x: only src2 may be zero)

**Checked by.**  1. 2394. 2. 2398. 3. sv_src2_range 1500-1545 (shift case table). 4. op list 2392.

**Tried.**  p4 e1-e9, f1: x+(y>>31) etc. with y>=0, y in [-1,0], y==0 agree at every level.

**Open.**  nothing

## `sv_try_fold_singleton`

- hash: aa1ac323f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replaces a pure int32 arithmetic def whose dest range is a single value by that constant.

**Needs.**  1. dest's range is true and singleton
2. dest plain int32 def, not volatile
3. op is one of the listed arithmetic ops with no side effect

**Checked by.**  1. 2421, relies on every seed being sound. 2. 2423. 3. 2410-2418.

**Tried.**  p2-p5: many singleton ranges (x*0, x%1, shifts of bounded values) agree.

**Open.**  Soundness rests on the seeds above; the dest slot may also carry branch-refined facts for multi-def VARs (sv_slot rejects multi-def TEMPs only).

## `sv_try_fold_div_pow2`

- hash: bdbc8b9431
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Rewrites signed x/2^n to SHR n and x%2^n to AND 2^n-1 when x>=0.

**Needs.**  1. op DIV/IMOD, no barrel shift, plain int32 dest, src1 INT32
2. k a plain imm power of two in 2..2^30
3. x range valid and lo>=0
4. SHR/AND of a non-negative equals trunc div/mod

**Checked by.**  1. 2434,2438. 2. 2438,2440-2441. 3. 2441. 4. arithmetic.

**Tried.**  p3 c1, p4 f2/f3 agree (x/8, x%16 with x in [0,100]).

**Open.**  nothing

## `sv_try_fold_below_divisor`

- hash: f10c8aac28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites x%k to x and x/k to 0 when 0<=x<k (k const above the range, or a register above x by range, relation or symbolic bound).

**Needs.**  1. op IMOD/UMOD/DIV/UDIV, no barrel, int32 dest
2. x not immediate, range lo>=0
3. const k: k>hi, or k unsigned >=2^31 for the unsigned ops
4. register k: k>x as a signed relation (an unsigned relation would allow a negative divisor)
5. a zero divisor is excluded by k>x>=0

**Checked by.**  1. 2463-2464. 2. 2468-2469. 3. 2476. 4. sv_rel_holds / sv_sym_verdict / range klo>hi 2482-2483. 5. follows from 3-4.

**Tried.**  p1: x>=0 && (unsigned)x<(unsigned)y then x/y, x%y with y=-2,-3 : relation was not taken (2486-2490 not run), outputs agree. p3 c2,c3,c4 agree.

**Open.**  Relation sources other than compares (sv_sym_verdict) not tried with signedness.

## `sv_enter_and_test`

- hash: c2d52cd4f3
- status: draft
- report: vrp-and-test-narrowed-64bit-operand-gets-32bit-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  On a branch edge of `T <- x AND #k ; T ==/!= 0` it narrows x's 32-bit range (or the 64-bit unsigned range / sign) in scope.

**Needs.**
1. The compare is ==/!= against 0 (or TEST_ZERO), no barrel shift.
2. T is a single-def TEMP defined by an AND with a plain immediate; x has the same width.
3. x is unchanged between the AND and the branch (x's slot is a single value).
4. The mask value used equals the mask the AND applies (width/extension of the immediate), for 32 and 64 bits.
5. 32-bit: x in [-2^m, 2^m-1] so bit m is the sign; the bound ~k&(2^m-1) / [-2^m,-1] is then exact.
6. 64-bit: unsigned bound ~k / lowest set bit of k, and sign64 only for bit 63 in k (EQ) or k == bit 63 (NE).
7. The 64-bit slot has one definition in total (phi included).

**Checked by.**
1. 2902, 2906, 2909-2913
2. 2917-2928
3. NOTHING for TEMP x with phi + in-place def (sv_slot checks only def_count); VAR/PARAM by var_stable/param_stable (sv_slot). NOTHING checks that x's vreg is itself 32-bit: an INT32 low-word view of a 64-bit vreg (made by and64_narrow) passes 2927 and 2929, and 2959 pins the whole 64-bit value. BUG, see and64-imm32-mask-sign-extended-in-vrp.md (Opus verification: coverage shows the 32-bit path, not 2934, ran).
4. 32-bit: 2943 sv_read_const32; 64-bit with a 32-bit-typed kop (2934): NOTHING, not shown to misbehave.
5. 2952-2957
6. sv64_enter_and_test 1281/1283, 2936-2939 (correct for the true mask)
7. 2935 uses sv64_operand_slot; but sv_set_sign64 at 2937/2939 uses xslot from sv_operand_slot (no def_total check) - NOTHING

**Tried.**
- b1.c: 32-bit EQ/NE masks at bits 2,3,5,6,30,31 with and without a prior range on x: same.
- b2.c, and64_imm32_signext.c: 64-bit masks 0xf0, -2, 0x8000..., 0xffffffff80000000, 0x80000000: g1 hit (the bug under condition 3: and64_narrow made the AND 32-bit, so the 32-bit path ran); the others same.
- Condition 3 and 7 (phi-defined re-defined TEMP): not tried, no program built.

**Open.**  Conditions 3 and 7 are unattacked. Lines 2907, 2913, 2919, 2922, 2925, 2928, 2931, 2934-2940 (partly), 2944 were not all reached by my programs.

## `sv_seed_def`

- hash: f91d975ffd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Records an int32 [lo,hi] range for the dest vreg of a value-producing IR op, from the op's own semantics and the ranges of its sources.

**Needs.**
1. dest is a single-def tracked slot, not an lval/sym (2285, 2287-2289 via sv_slot).
2. A fused barrel shift never reaches an op that reads src2 raw (2291).
3. A range copied by ASSIGN/LOAD/ZEXT is still true after the op narrows or widens (dest btype vs src btype; truncating ASSIGN, 64-bit vreg slot).
4. Narrow loads (LOAD_INDEXED/POSTINC/lval) bound dest by the access width and signedness of the memory, not of the dest type (2310-2313, 1988-1990).
5. Arithmetic ranges (ADD/SUB/MUL/SHL) are only kept when they fit int32 without wrap, or when signed overflow is UB (nsw) and dest/srcs are all signed int32 (2005-2011, 2055, 2164).
6. SHR/AND/SAR/UMOD/IMOD/DIV/UDIV bounds hold for the operand's real signedness/width (2127, 2139-2142, 2178, 2037, 2061).
7. OR/XOR/SELECT hulls are sound (2072-2079, 2088-2090).
8. SUB/midpoint relations (a<b => a-b<0) hold at this block and do not depend on wrap (2014-2023, 2341-2342).
9. sv_set_intersect with an empty meet drops the fact instead of inventing one (511-512).

**Checked by.**
1. 2282-2289 (sv_slot 191-221: def_count>1 rejected, unstable VAR/PARAM rejected).
2. 2291.
3. NOTHING for a 64-bit vreg's int32 slot being type-blind (sv_operand_slot does not look at btype); narrowing int casts reach here as UBFX/SBFX (2317), which the width bound covers.
4. 2310-2313 for the indexed forms (never ran); 1985-1990 for lvals.
5. 1512-1513 (sv_nsw), 2005-2011, 2055, 2164.
6. 2139 (is32), 2147-2152, 2176-2178, 2061.
7. 2072, 2088.
8. 1496, 1506 (sv_rel_holds), 2014 (nsw and no barrel shift).
9. 511-512.

**Tried.**
- out/t1.c, t2.c: casts of ranged int/unsigned to (u)char/(u)short after +,*,>>,/,<<: same (casts become UBFX/SBFX).
- out/t3.c, t8.c: 32<->64 conversions (zero/sign extension of negative-range unsigned values, then DIV/MUL/%/|/& and truncation back): same.
- out/t4.c, t6.c: SHR/UMOD/IMOD/UDIV/XOR/OR/MUL/DIV, SELECT, SUB with dominating a<b/a<=b, midpoint: same.
- out/t5.c, t9.c: narrow array loads, post-increment pointer loads, BOOL/SETIF/SELECT, widening multiply ZEXT: same.
- out/t7.c: 64-bit AND/OR/XOR/SHL/SHR/MOD with int32 truncation: same.

**Open.**  Weak: the code ran (32-42 of 50 lines per program) but LOAD_INDEXED/LOAD_POSTINC lines 2310-2313 never ran (the loop/array loads were not lowered to those ops), ZEXT body 2339 ran in out/t9 only (Opus: corrected from "never ran"), and 2292 (barrel shift on a non-ADD/SUB op) never ran. Whether a 64-bit vreg's int32 slot can hold a range that is only true for the sign-extended view of an unsigned value was not shown either way. sv_seed_midpoint (2341-2342) ran in t2-t9, but only t4.c k8 and t6.c s5-s8 aim at its relations (Opus: corrected from "one program only").

## `sv_try_fold_regreg`

- hash: 3a9628e6ac
- status: draft
- report: vrp-regreg-fold-ignores-barrel-shift.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Folds a block's leading `CMP a,b ; JUMPIF c2` to a JUMP or NOP when the block's only predecessor (its idom) ends in `CMP a,b ; JUMPIF c1`, the block is the fall-through edge (so !c1 holds), and !c1 decides c2.

**Needs.**
1. The block has no entry except the idom's fall-through (no label address, asm goto, switch entry, setjmp).
2. The CMP is the first real instruction of the block, so nothing runs between the pred's JUMPIF and it.
3. Nothing redefines a or b (vreg or memory behind an lval) between the pred's CMP and its JUMPIF.
4. The two CMPs read the same value: same vreg, flags, width, signedness, offset, no barrel shift on either side, not volatile.
5. The block is the fall-through edge of the pred's JUMPIF, not the target (and not both).
6. Swapped operands: the swapped token is right; the implication table (vrp_cmp_implies) is sound, signed and unsigned never mixed.
7. The folded CMP feeds only the one JUMPIF (no other flag reader) and its use is dropped from the use lists.
8. The dead edge's phi operands are removed.

**Checked by.**
1. vrp.c:2729 (num_preds == 1 and pred == idom); the CFG counts an IJMP to a label as a predecessor (out/b1.c: the label block has two preds, function bails at 2729).
2. vrp.c:2731.
3. NOTHING (2748 takes the last CMP before the JUMPIF, but nothing tests that no instruction between them writes a or b or their memory).
4. vrp.c:2756 (volatile); vrp.c:2760-2765 sv_same_operand (vreg, lval, sym, llocal, local; not width, type, offset); barrel shift NOTHING (open report).
5. vrp.c:2773.
6. vrp.c:2762-2763, 2776-2786 (vrp_cmp_implies/negate in cond_util.c, not reviewed).
7. vrp.c:4579-4588 caller (CMP is followed by the next real instruction, which is the JUMPIF; a JUMPIF ends its block).
8. vrp.c:2788 sv_commit_jumpif -> ssa_drop_phi_edge (not read).

**Tried.**
- 1: out/b1.c, b2.c (asm goto), b3.c (computed goto table): all bail at 2729, not folded. out/b4.c (setjmp) was unclean.
- 2/5: out/g1.c, g3.c: the nested-if form `if (a<b) { if (a<b) ... }`, inside loops, goto and switch; the fold ran through 2791 in g3, same.
- 6: out/g1.c, g3.c, e1q.c, d4.c, e4.c: signed/unsigned casts, swapped operands, EQ/NE/LT/GT/ULE: same.
- 4: out/g2.c (volatile, lval, float, 64-bit) reached only 2757 (the CMP is not leading, or another pass folds it first), so it shows nothing; h2.c (different widths through a pointer cast) never reached 2770, because pointer loads are separate LOAD temps in SSA and CMP operands are plain temps.
- 3: not run; I found no source that puts a store or redefinition between a CMP and its JUMPIF (the front end emits them adjacent, the CMP operands are SSA temps here).

**Open.**  Weak: the fold fires only on the nested-if shape and the lval/memory-operand paths (the only ones where 3 and 4 matter) never ran. Not looked at: cond_util.c token functions, ssa_drop_phi_edge, 64-bit and float CMP forms, CMP operands with a barrel shift (open report). h1.c (a[0]/a[1] offsets) was missed.

## `sv64_src32`

- hash: 2379863989
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Computes a non-negative `[lo, hi]` value range (`*lo >= 0`) for a 32/16/8-bit IR operand `op` (used by 64-bit zero-extension tracking) by querying `sv_operand_range` or tracing up to 4 single-def non-barrel-shifted instructions (`SETIF`, `BOOL_*`, `ASSIGN` including bounded 64-bit narrowing, `UBFX`, `AND #k`, `SHR #k`).

**Needs.**
1. Restricts input `op.btype` to `INT32`/`INT16`/`INT8` and refuses barrel-shifted definitions, dereferences, symbols, or multi-def vregs (`ssa_opt_def_total(vi) != 1`).
2. `TCCIR_OP_ASSIGN` from `INT64` verifies `!d1.is_lval && uhi <= INT32_MAX` so the low word equals the full 64-bit value.
3. `TCCIR_OP_UBFX` maps width `0` -> `8` and requires `width < 32` before `(1LL << width) - 1`; `TCCIR_OP_SHR` checks `1 <= k <= 31`.

**Checked by.**
1. vrp.c:655,660-667 check btype, `depth > 3`, `!is_lval`, temp vreg, single-def `def_instr >= 0`, and `!tcc_ir_barrel_shift_at`.
2. vrp.c:681-693 enforce `INT64` `uhi <= INT32_MAX` or recurse with `!d1.is_lval` and `depth + 1`.
3. vrp.c:696-722 handle UBFX width `0 -> 8` and `< 32`, `AND k >= 0`, and `SHR 1 <= k <= 31`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 38 of 57 lines of `sv64_src32` ran; not: 656, 662, 665, 668, 681-682, 685-693, 697, 701-703, 715, 723-725.

**Open.** Nothing.

## `sv_midpoint`

- hash: 2144a2a56e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Recognizes binary-search midpoint patterns `x + (t >> k)` / `x + (t / 2^k)` (`ADD` arm) or `(x + y) >> 1` / `(x + y) / 2` (`SAR`/`DIV` arm without `-fwrapv`) and outputs ordered endpoints `*xo <= vr <= *yo` (plus `*strict` for `vr < *yo`).

**Needs.**
1. Bails immediately under `-fwrapv` (`s->wrapv`) or non-32-bit-word definitions (`!sv_word_def`).
2. In the `ADD` arm, when `enc != 0` (`order == 0` only), checks barrel shift is `LSR` (`2`) or `ASR` (`3`) with count >= 1; without barrel shift, checks `DIV k >= 1` (`halves` requires `k >= 2`) or `SAR`/`SHR` with `1 <= k <= 31`, and checks `sv_is_span(sv_strip_bias(t), x, yo, &lt)`.
3. In `(x + y) >> 1` / `(x + y) / 2`, requires `sv_nsw` on `x + y`, `!tcc_ir_barrel_shift_at`, and `x <= y` (or symmetric `y <= x` swapped) via `sv_rel_at`, setting `*strict` only for floor `SAR >> 1` with `x < y`.

**Checked by.**
1. vrp.c:1647-1650 guard `s->wrapv` and `sv_word_def`.
2. vrp.c:1661-1689 enforce `enc` order/shift type, shift bounds, `k >= 2` for `DIV`, and `sv_is_span`.
3. vrp.c:1696-1727 check `sv_strip_bias`, `sv_nsw`, `sv_rel_at`, swap when `y <= x`, and `floor_div && LT`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 53 of 63 lines of `sv_midpoint` ran; not: 1648, 1662, 1701, 1708, 1712, 1716-1720, 1723.

**Open.** Nothing.

## `sv_sym_le`

- hash: 82647860cd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Proves the symbolic signed 32-bit inequality `a <= b + c` at `block` by structurally unfolding `ADD`/`SUB #k` (requiring `sv_nsw`), `SELECT`, `sv_midpoint`, and non-loop PHIs (`sv_sym_le_phi`), bounded by search budgets and active hypotheses `y->hyp`.

**Needs.**
1. Checks extreme bounds `c >= UINT32_MAX` (always true) and `a < 0 || b < 0 || c <= -UINT32_MAX` (false) before recursing, and bounds budget/depth (`<= 10`).
2. Every constant-offset step requires `!tcc_ir_barrel_shift_at`, `sv_word_def`, and `sv_nsw`.
3. Only invokes `sv_sym_le_via` transitive search at top level (`depth == 0`).

**Checked by.**
1. vrp.c:1840-1847 handle extremes, identity `a == b`, and budget/depth caps (`y->budget`, `s->sym_budget`, `depth > 10`).
2. vrp.c:1860-1895 enforce `sv_word_def`, `!tcc_ir_barrel_shift_at`, and `sv_nsw`.
3. vrp.c:1902 checks `depth == 0`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 44 of 52 lines of `sv_sym_le` ran; not: 1841-1843, 1847, 1852-1855, 1882, 1901.

**Open.** Nothing.

## `sv_cmp_verdict`

- hash: 64a51ae74b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Decides whether comparison instruction `cmp_idx` (under relation `tok`) is statically true (`1`), false (`0`), or unknown (`-1`), checking volatile guards, 64-bit verdicts, 32-bit type-bound tautologies, non-zero/interval bounds, phi-operand exclusions, and two-register interval/relational/symbolic proofs.

**Needs.**
1. Refuses to fold any comparison accessing volatile memory (`tcc_ir_instr_access_is_volatile`).
2. Checks 64-bit path `sv64_cmp_verdict` first; on 32-bit immediate path, only applies `INT32_MIN`/`INT32_MAX`/`-1` bounds when `cmp->x.btype != IROP_BTYPE_INT64`.
3. Register-register path checks `cq->op == TCCIR_OP_CMP` and `!tcc_ir_barrel_shift_at(ir, cq)` before reading `a`/`b` ranges/relations, and records `cmp->xvr` / `*b_vr` when decided.

**Checked by.**
1. vrp.c:2611 checks `tcc_ir_instr_access_is_volatile`.
2. vrp.c:2616-2642 delegate 64-bit first and guard `btype != IROP_BTYPE_INT64` on 32-bit extreme tautologies.
3. vrp.c:2670-2691 guard `TCCIR_OP_CMP`, `!tcc_ir_barrel_shift_at`, and write `xvr`/`b_vr`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 46 of 62 lines of `sv_cmp_verdict` ran; not: 2608, 2612, 2623, 2644-2649, 2654-2655, 2662-2663, 2671, 2675, 2682-2684.

**Open.** Nothing (note `vrp-edge-deref-compare-pins-pointer-phi.md` affects `sv_apply_edge` consuming `cmp.xvr`, not `sv_cmp_verdict` itself).

## `sv_seed_loop_phi`

- hash: 65495781e2
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Seeds the initial interval of a single-def `IROP_BTYPE_INT32` loop header PHI `p` by taking the hull `[lo, hi]` of all non-dominated entry edges and proving lower/upper bounds inductively across back-edges (`sv_ind_vr`) or via back-edge range narrowing (`sv_range_on_edge`).

**Needs.**
1. Only handles `IROP_BTYPE_INT32` PHIs with `ssa_opt_def_total == 1` and at least one non-dominated entry edge whose range is known.
2. Uses `sv_ind_vr` with hypothesis `[bound[side], dir]` only when `bound[side]` stays strictly inside `(INT32_MIN, INT32_MAX]` / `[INT32_MIN, INT32_MAX)`.
3. For any side unproven by induction, falls back to back-edge `sv_range_on_edge` hull combined with entry `[lo, hi]`, enforcing strict bounds `olo > INT32_MIN` / `ohi < INT32_MAX`.

**Checked by.**
1. vrp.c:3297-3316 check `INT32`, `def_total == 1`, valid pred blocks, known entry ranges, and `entries != 0`.
2. vrp.c:3319-3330 guard `INT32_MIN`/`INT32_MAX` endpoints and require all dominated back-edges satisfy `sv_ind_vr`.
3. vrp.c:3338-3362 intersect `blo`/`bhi` across all back-edges with strict `INT32_MIN`/`INT32_MAX` checks before calling `sv_set`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 50 of 52 lines of `sv_seed_loop_phi` ran; not: 3316, 3357.

**Open.** Nothing.

## `sv_prove_below`

- hash: bd6458f3fb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Recursively proves unsigned 32-bit ordering `v <u y` (if `strict`) or `v <=u y` (if `!strict`) via equality, constant zero, interval bounds, decrement-IV entry guards (`sv_dec_iv`), non-loop PHIs, `VAR` all-stores traversal (`sv_load_var_writes`), and `w + 1` / `w - 1` (`sv_nonzero`) chaining.

**Needs.**
1. Requires `v.btype == IROP_BTYPE_INT32`, checks `vl >= 0 && yl >= 0` for unsigned-range comparisons, and respects recursion cap (`sv_chain_step`) and `s->stored` VAR re-entry guard.
2. When inspecting a `VAR` write list `w`, rejects `lval` values or stale non-current writes (`!sv_write_is_current`).
3. For `w - 1 <= y` / `< y` (`!strict` or `strict` via `c == -1`/`1`), requires `sv_nonzero(s, a, depth + 1)` so `a = 0` cannot wrap around to `UINT32_MAX`.

**Checked by.**
1. vrp.c:4142,4152-4162 enforce `INT32`, non-negativity, `sv_chain_step`, and `s->stored` check.
2. vrp.c:4195-4206 verify `!wv.is_lval` and `sv_write_is_current` inside `s->stored++`/`--` bracket.
3. vrp.c:4212-4222 guard `!tcc_ir_barrel_shift_at`, plain `INT32` `a`, and call `sv_nonzero` on the decrement path.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 32 of 58 lines of `sv_prove_below` ran; not: 4143, 4148, 4151, 4154-4156, 4162, 4177-4179, 4183-4186, 4195-4206, 4214, 4218, 4222.

**Open.** Nothing.

## `sv_visit`

- hash: 81fc236c02
- status: draft
- report: vrp-regreg-fold-ignores-barrel-shift.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Dominator-tree block visitor for `ssa:vrp`: seeds block PHI/def intervals and `sv_strnlen_zero` facts, runs conditional branch/setif/select and scalar identity/div/sext/zero/modulo/singleton folds, invalidates `term[block].state` on compare folds, and records outgoing PHI edge ranges.

**Needs.**
1. Skips `NOP`s between `CMP`/`TEST_ZERO` and its paired `JUMPIF`/`SETIF`/`SELECT`, and clears `s->term[block].state = 0` whenever a compare/branch fold fires.
2. Compare/reg-reg fold `sv_try_fold_regreg` (L4588) must not ignore barrel shifts on the `CMP` instructions (`vrp-regreg-fold-ignores-barrel-shift.md`).
3. Always finishes the block by calling `sv_record_phi_edges(s, block)`.

**Checked by.**
1. vrp.c:4577-4600 skip NOPs cleanly and reset `s->term[block].state = 0` if `fired`.
2. L4588 calls `sv_try_fold_regreg` without filtering barrel shifts (`vrp-regreg-fold-ignores-barrel-shift.md`).
3. vrp.c:4619 calls `sv_record_phi_edges(s, block)`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 47 of 50 lines of `sv_visit` ran; not: 4613-4615.

**Open.** Links open report `vrp-regreg-fold-ignores-barrel-shift.md` (reached from L4588).
