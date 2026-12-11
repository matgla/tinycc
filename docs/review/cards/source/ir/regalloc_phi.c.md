# source/ir/regalloc_phi.c

## `ra_coalesce_graph`

- hash: d8aff173c3
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Builds a per-def interference graph over the vregs that are copy-related (ASSIGN `d <- s`, and `d <- s +/- imm`
at level 3), merges non-interfering INT/LLONG classes by union-find (Briggs-style degree gate, nested-extent bypass), and
rewrites the chosen representative's SSAInterval to the union range and flags the others `coalesce_to`, so the linear scan
gives the whole class one register.

**Needs.**
1. The liveness it uses (live_out per block, walked backwards per def) agrees with ra_build_intervals on what an
   instruction defines and reads (ra_co_ops), including the deferred FUNCPARAMVAL reads at the matching CALL.
2. The CFG has every control edge (indirect jumps excluded, switch tables modelled), and the dataflow reaches the fixpoint.
3. Two classes are merged only when no member of one is live-out of a def of a member of the other, the one copy `d <- s`
   being the only exemption, and only for a pure register copy (no deref, no imm).
4. Class-level interference is checked on the whole class at union time (transitive case: seed 860).
5. A dest defined in several blocks (phi result) is admitted only for loop phis / provably safe arms: a conservative filter on top of 3.
6. Only same-type single-register INT or LLONG-pair intervals, not addrtaken, precolored, param or volatile, are merged.
7. The scan must see the class as ONE interval covering the union of the members' ranges (rep widened, flags, use counts, call crossing).
8. A copy between two vregs of one reg_type moves a whole value (no truncation / extension hidden in an ASSIGN).
9. Memory/size bails and the `guard++ < nb + 4` fixpoint bound do not cut the dataflow short.

**Checked by.**
1. regalloc_phi.c:1151 ra_co_ops (copied from ra_build_intervals, not shared); deferred reads 1523-1552 + uses at 1579, 1627, 1759, 2097.
   One difference seen, not reachable so far: a VAR-dest STORE is a use here (inplace_def needs TEMP, 1176) but a def in
   regalloc.c:~395-410 (see Open).
2. 1475 (IJUMP bail), 1463; switch edges come from tcc_ir_cfg_build (not read). Fixpoint 1656-1678.
3. 2048-2101 (edges at every def against the live candidate set, copy_src exempt only for non-lval ASSIGN 2062-2068),
   2182-2187 (union test over all members of ra against rb).
4. 2182-2187 walks every member of ra, and neighbours go through UF_FIND at 2184.
5. 1882-1964 (loop-phi, loop-entry, diamond containment tests).
6. 2157-2161 (types, r1, addrtaken, precolored, is_param), 1869 volatile, 1851 loop_split. Flags are checked on the two
   ROOTS at merge time, which covers every member because each member was a singleton root at its first merge.
7. 2282-2302 (density gate, rep widened, co_member on all). No gap can be taken by another value because the rep stays
   one active interval over [lo,hi].
8. NOTHING (the edge test 1844-1846 looks at vregs and lval only; no btype/width comparison).
9. 1491 (bail on size), 1656 (bound is nb+4, a pass settles at least one block; not proved).

**Tried.**
- 8: c1.c (unsigned char / signed char values merged through diamond arms and loop copies), e1.c (bitfield read-modify-write
  through struct copies), same.
- 1/deferred params: b3.c in a loop HITS, but TCC_NO_COALESCE=1 gives the same wrong output, so the culprit is the scan
  (ra_safe_loop_phi_coalesce), see the report; c2.c (no loop) same. a4.c, d-series same.
- 3/4/5: a1-a4, b1, b2 (irreducible two-entry loop), b4 (switch merge), d1.c (diamond whose sibling def falls in the
  source's range, loops with conditional copies), d2.c (loop-entry copy), c3/e3 (64-bit pair rotate, shifts, mul, div),
  e2/e4 (select, mla, clz, ror, switch rotate), p1-p4 (14 live values: high_pressure, gapless-only path, runs 1766-1774),
  300+ generated programs (gen.py: swaps, diamonds, nested for, switch, deferred-param calls; gen2/gen3: 10-14 variables,
  unsigned long long), also with TCC_COALESCE=3 (runs the `d <- s + imm` edges 1855-1859): all same.
- 9: not attacked (no function with a nest depth near nb).

**Open.**
- Lines that never ran in any program: 1476-1477, 1502-1503 (env/bail), 1721 and 1724-1733 only partly (complex types),
  1852 (loop_split entry copy), 1870 (volatile), 2084 (CSR adjacency: the bit matrix was always smaller), 2270 (pref reg),
  2283-2285 (density gate reject), 2294.
- The VAR-STORE def/use mismatch between ra_co_ops and ra_build_intervals: for it to matter the VAR must also be a copy
  candidate (non-lval vreg ASSIGN) while its stores are not promoted; no such IR was found in the dumps of ~20 programs.
- asm goto / setjmp edges (host-agreement impossible in this setup), LLONG-INT mixed widths, the stage-2 bound at depth.
- Verdict: weak for 8, 9 and the uncovered lines; the main interference/union logic was hit hard from many shapes and held.

## `ra_resolve_phis`

- hash: 16cac1a116
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces the phi nodes in ssa->block_phis by ASSIGN copies at the end of each predecessor block (a parallel copy per
edge, cycles broken with a temp), rebuilds the instruction array, and remaps jump, switch-table and frame-scope indices.
The only caller (regalloc_entry.c:3217) runs it pre-RA (ra_phi_resolve_pre_ra_mode=1), so lines 990-1066 (post-RA tail) and
the post-RA branches of the helpers are dead code in practice.

**Needs.**
1. Every phi operand edge (pred, succ) gets its copy exactly on that edge: a pred with one successor takes it at its end; a JUMPIF pred takes the target-edge copies behind an inverted JUMPIF + JUMP, the fall-through copies behind it.
2. No phi copy runs on a path where its destination holds a live value (lost copy): preds with more than one successor must have their edges split or handled per edge.
3. The parallel copy is correct: no copy overwrites a source another pending copy reads; a cycle is broken with a temp that has the right type.
4. The CFG and ssa->block_phis describe the same code (no pass retargeted a jump while phis were live); no phi arm is dropped.
5. Control flow the function cannot place copies on (IJUMP, asm goto, setjmp) never reaches it.
6. The copies stay clear of the flags between compare and JUMPIF; the inverted condition is the exact negation (also for floats/NaN).
7. old_to_new covers every old instruction; every jump, JUMPIF, switch-table entry and default is remapped to the block start including its inserted copies (a jump to a block that only has a terminator lands on that block's copies); targets are sentinel-encoded for the new skip jumps.
8. Output and operand pool capacity: array and pool grow as needed; no pointer into the old pool is used after a realloc.
9. Phi operands with vreg < 0 (undefined on that path) need no copy; if no copy is needed at all the phis may stay.
10. Copy width/type (btype) fits the phi: 64-bit, double, float, narrow ints, the cycle temp too.

**Checked by.**
1. 686-697, 877-883 (per pred, succ_filter -1), 784-865 (JUMPIF edge split); the warning at 799 only reports a shortfall.
2. cfg/ssa construction: switch targets and plain jumps go through one-JMP trampoline blocks in every dump I saw (sw2, sw4 at -O1, -O2, -Os), so every non-JUMPIF multi-successor edge has a block of its own; JUMPIF edges are split by 784-865. No line in this function checks it.
3. 209-240 (dest vs pending sources by vreg), 592-638 (cycle break; all remaining copies are cycle members by the in-degree argument).
4. NOTHING in this function beyond the warning at 799-806 (stderr only, miscompile goes on). Callers guard_collapse.c:43-56 and cprop.c:1306 repair it by hand; not re-attacked.
5. ssa.c:153-168 ssa_has_unsupported_ops (IJUMP, SETJMP, NL_SETJMP, func_has_asm_goto skip SSA).
6. 784-865 (copies behind JUMPIF); 242-257 ra_invert_cond (complete for the int tokens; default `tok ^ 1`). Floats: ff.c, fd.c same.
7. 770-893 (every block copied; old_to_new written for all i), 902-929, 887-888 (copies belong to terminator-only blocks), 851 (skip target sentinel). Switch-table target == old_n is not remapped (925) but a function ends in a return.
8. 755-761, 444-455 (grow), 459-469 (pool grow, re-read of pool after emits at 850).
9. 687 and 688 skip them; 738-741.
10. 623-628 + 555-583, 471-484 (btype from phi).

**Tried.**
- 2 (lost copy at switch / computed goto): sw1.c, sw2.c, sw3.c, sw4.c switch in a loop with the old value read on the other edges, same; ij1.c, ij2.c computed goto: "missed", SSA is off for IJUMP (5).
- 4 (CFG/phi desync): not attacked; the warning path (799-806, 800, 804-805) never ran.
- 6 float inversion: ff.c, fd.c (all six comparisons, float and double, NaN inputs, phi copies on both edges), fl1.c: same.
- 3 and 10 (cycles, types): cy1.c swaps of int8/uint8/int16/uint16/int32/int64/float/double/_Bool, 3- and 4-cycles, a struct; jc1.c do-while swaps with 64-bit and double; lc1.c lost-copy shapes: same (170 of 235 lines ran).
- 9 (undefined operands): ud1.c conditionally defined variables in loops: same. Line 739 (nothing to do) never ran.
- nl1.c nested loops with continue, switch with fallthrough, 64-bit: same.

**Open.**
- Condition 4 is not guarded in this function and was not attacked (needs a pass that changes jumps while phis are live; the fuzz history in guard_collapse.c says it happened).
- Condition 2 for switch/default edges depends on the front end and jump threading never putting a phi-carrying block directly behind a SWITCH_TABLE or the cases of a loop-carried phi; the dumps show trampolines, but no code here enforces it. A direct edge from a switch block to a block that has phis and whose phi destination is live on the switch's other edges would be a lost copy.
- Switch tables with target == old_n, the 800-805 warning, 792 (fallthrough_block < 0), 913-915 and 854 never ran.
- Lines 990-1066 and the post-RA branches of the helpers are unreachable (pre-RA is the only caller); not reviewed.
- Operand-pool/instruction growth (ra_phi_out_instr, 444-455) hit only for JUMPIF with target == fall-through; not driven.

## `ra_phi_stats_add_participant`

- hash: f284a19377
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Appends `vreg` to the deduplicated participant list of `stats`, growing the array when full; logging only.
**Needs.** None beyond the types.
**Checked by.** NOTHING.
**Tried.** Not run: compiled out unless TCC_LOG_LS (line 31); judge builds never execute it.
**Open.** Lines 40-42: `tcc_realloc` result is stored before `participant_cap` is updated, so a failed realloc leaves a dangling pointer; logging only.

## `ra_phi_stats_has_participant`

- hash: c84b45e855
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns 1 when `vreg` is in the participant list of `stats`; logging only.
**Needs.** None beyond the types.
**Checked by.** NOTHING.
**Tried.** Not run (TCC_LOG_LS off, line 48).
**Open.** Nothing.

## `ra_interval_reg_count`

- hash: 2b619799fa
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Fills `regs` with the non-spilled, allocated registers (r0, r1) of `li` and returns how many; 0 for a NULL or stack-allocated interval.
**Needs.**
1. An interval with `offset != 0` lives on the stack and has no register to compare (line 59).
2. `PREG_SPILLED`, `PREG_NONE` (0x1f) and the 0xffff sentinel all mean "no register" (lines 62, 65).
**Checked by.** 1: line 59. 2: lines 62 and 65; NOTHING for the claim that these are the only three encodings of "none" (PREG_REG_NONE equals PREG_NONE, tccir.h:28-29).
**Tried.** Dead in the live configuration: only `ra_interval_locations_overlap` calls it, only from the post-RA branch of `ra_phi_copy_dest_clobbers_pending_source`, and `ra_phi_resolve_pre_ra_mode` is 1 for the only caller of `ra_resolve_phis` (regalloc_entry.c:3214-3219). p2_swap_pressure.c (15 live ints, 8 long longs across a rotating loop, spills) did not reach it.
**Open.** r0 and r1 both counted even when equal (32-bit value in a pair-encoded interval gives the same register twice; harmless for the overlap test).

## `ra_interval_regs_overlap`

- hash: 0412abe073
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns 1 when `a` and `b` have a physical register in common; 0 when either is NULL or on the stack.
**Needs.**
1. `regs` of two entries is enough for `ra_interval_reg_count` (line 72).
**Checked by.** 1: line 72 with lines 61-66 of `ra_interval_reg_count` (at most r0 and r1).
**Tried.** Dead path, see `ra_interval_reg_count`.
**Open.** A stack interval never overlaps a register interval by this test; correct only while a value never lives in both at once at one point.

## `ra_interval_locations_overlap`

- hash: d096d72f6d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns 1 when two intervals share a stack slot, or when both are in registers and share one; 0 if either is NULL.
**Needs.**
1. Two intervals never share a stack slot unless they are the same slot value (line 87).
2. An interval that is on the stack (`offset != 0`) is not also in a register, so a register of the other one cannot alias it (line 86-87).
**Checked by.** 1: line 87. 2: NOTHING.
**Tried.** Dead path (post-RA branch only), see `ra_interval_reg_count`. p2_swap_pressure.c spilled participants without a difference.
**Open.** Whether `offset != 0` can coexist with a valid r0 (a value reloaded into a register); if it can, line 86 reports "no overlap" for a register that the pending source will be read from.

## `ra_phi_copy_is_identity`

- hash: 9bffb82fed
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns 1 when dest and src live in exactly the same place (same stack offset, or same r0 and same r1), so that the copy can be dropped; never in pre-RA mode.
**Needs.**
1. Pre-RA there is no allocation to compare (line 201).
2. A stack destination with `offset == 0` and `r0 == PREG_NONE` is unallocated, not "same as an unallocated source" (caller must test it first).
3. Same r0 and r1 implies same value at the copy point: the register of dest is dead there and holds src.
**Checked by.** 1: line 201. 2: `regalloc_phi.c: ra_phi_copy_needed` line 274; the other caller `regalloc_post.c:1086` does not test it — NOTHING. 3: NOTHING (SSA: dest is defined by the phi; relies on the allocator never giving one register to two values live at the copy).
**Tried.** ra_phi_copy_needed never reaches line 203 (pre-RA returns at 272 in every program: p1-p8). regalloc_post.c:1086 is the only live caller; under a quarter of its lines ran in any of the 8 programs, so coalescing of phi copies did not meet an identity pair there.
**Open.** The caller at regalloc_post.c:1086: whether it tests `r0 == PREG_NONE && offset == 0` itself; two unallocated temps would read as identity (r0 == r0) with nothing to pin. Not looked at.

## `ra_phi_copy_dest_clobbers_pending_source`

- hash: a4323f5e01
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns 1 when copy `copy_idx` writes a location (pre-RA: a vreg; post-RA: a register or slot) that a not-yet-emitted copy still reads as its source, so the scheduler must wait.
**Needs.**
1. Pre-RA: vreg equality is the right notion of "same place" (lines 220).
2. Pre-RA: every pending copy whose source is needed later is in `copies[0..copy_count)` (all phis of every successor of the block are in one set).
3. A copy whose destination is never read still counts as a clobber (conservative).
4. Post-RA: `tcc_ir_vreg_live_interval` of a valid src never returns NULL when it overlaps; NULL is treated as "no clobber" (line 236 via line 84).
**Checked by.** 1: line 220. 2: `regalloc_phi.c: ra_collect_phi_copies_for_pred` and `ra_resolve_phis` (copies_per_block counts all successors; -1 collects all); for a JUMPIF block the two edge sets are scheduled separately — NOTHING for "a dest on the target edge is not a source on the fall-through edge", which is true only because the two sets never share vregs. 3: lines 217-221 (no read check). 4: line 84 of `ra_interval_locations_overlap`; NOTHING.
**Tried.** Needs 2: p3_while_conds.c and p6_edges.c (JUMPIF back edge with copies on both edges, nested loops with `continue`), p4_switch.c and p8_manypreds.c (three-successor switch, `goto` into a case block so the case block has several predecessors) — same. The "clobbers" answer (line 221) never executed: every C swap goes through a temp, so no phi operand names another phi's destination. Needs 4: dead path, not reachable.
**Open.** Whether any optimization can produce a real cycle (`x = phi(.., y)`, `y = phi(.., x)`); if none can, lines 605-637 of `ra_emit_scheduled_phi_copies` (cycle temp) are dead too. Post-RA lines 226-239: dead, see `ra_interval_reg_count`.

## `ra_invert_cond`

- hash: 0498657295
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Maps a comparison token to its negation (the condition under which the JUMPIF does not jump).
**Needs.**
1. Every token a JUMPIF can carry is in the switch or is paired with its negation by `tok ^ 1` (line 255).
2. The negation is exact for signed, unsigned and float operands alike (float compares use the same tokens).
**Checked by.** 1: tcc.h:3280-3291 (ULT/UGE, EQ/NE, ULE/UGT, LT/GE, LE/GT all listed; Nset/Nclear would fall to `tok ^ 1`, which is also right). 2: NOTHING.
**Tried.** p3_while_conds.c: `<`, unsigned `<`, `!=`, `float >=`, `double >`, `unsigned long long <=`, `==` on a JUMPIF back edge with phi copies; p7_conds2.c: `>`, unsigned `>`, `<=`, `float !=`, `==` break, `long long <`. All same at every level.
**Open.** `default: return tok ^ 1` is right for the 12 tokens after TOK_LAND only; no other token reaches it.

## `ra_phi_copy_needed`

- hash: c6a84230e0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns 1 when phi operand `operand_idx` needs a copy in the predecessor; 0 when the destination has no live interval, the source vreg is invalid (pre-RA), or dest and src are already the same location (post-RA).
**Needs.**
1. `dest_li == NULL` means the destination is never read, so no copy is needed (line 262).
2. Counting (`ra_count_phi_copies_for_pred`, the `copies_per_block` loop) and collecting (`ra_collect_phi_copies_for_pred`) call it on the same operands with the same state, so the count equals the number collected.
3. Pre-RA: a valid source vreg always needs a copy (line 272).
4. Post-RA: `r0 == PREG_NONE && offset == 0` means unallocated (line 274) and such a destination is safe to leave unwritten.
5. Post-RA: identity means the copy is a no-op AND the values are equal (same condition 3 of `ra_phi_copy_is_identity`).
**Checked by.** 1: line 262; NOTHING for "never read". 2: same predicate `pred_block == b && vreg >= 0` at lines 376 and 413 and 686-688, both scans over `ssa->block_phis`; the function is idempotent (sets `phi_pinned` only) — checked by reading. 3: line 272. 4: line 274; NOTHING for "safe". 5: line 279 and `regalloc_phi.c: ra_phi_copy_needed` lines 280-282 pin both intervals.
**Tried.** Needs 2: p4_switch.c, p5_big.c (96 phi copies per back edge, 48 variables), p8_manypreds.c — same, and no "phi copies dropped" warning in the IR dump. Needs 4: dead path (line 274 never ran). Needs 1: no program produced a phi whose destination has no interval.
**Open.** The `copies_to_jumpif_succ` check in `ra_resolve_phis` (line 698) compares against the block's `sb` while `ra_count_phi_copies_for_pred` is called with the JUMPIF's own target block; they agree only if `copies_to_jumpif_succ[pred]` is that same block (it is: line 673). Post-RA lines 274-285: dead.

## `ra_phi_pred_candidate`

- hash: e36011b710
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns the predecessor block index of a phi operand when it is a real block and the operand has a vreg, else -1.
**Needs.**
1. `nb` is the number of CFG blocks, the same bound the scans in `ra_resolve_phis` use (line 686).
2. `vreg < 0` marks "no value on this edge".
**Checked by.** 1: `regalloc_phi.c: ra_phi_pred_index_build` passes `cfg->num_blocks`; the scans use the same test inline (line 686). 2: NOTHING.
**Tried.** Needs 2: line 292 never ran in p1-p8; no program produced a phi operand with a negative vreg (it is the guard `ra_resolve_phis` shares at line 687, so both drop it).
**Open.** Nothing.

## `ra_phi_pred_index_free`

- hash: 07f03a88cf
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Frees the three arrays of a predecessor index and nulls them.
**Needs.** None beyond the types (tcc_free accepts NULL; `ra_phi_pred_index_build` leaves phi/opidx NULL when the index is empty).
**Checked by.** NOTHING.
**Tried.** Ran in every program (p1-p8), no sanitizer report.
**Open.** Nothing.

## `ra_phi_scan_range`

- hash: a0da805647
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Turns a successor filter into the inclusive block range a scanner walks: all blocks for a negative filter, the one block for a valid index, nothing for an out-of-range index.
**Needs.**
1. `cfg->num_blocks` equals the bound of `ssa->block_phis` (line 358).
2. A filter naming a block with no phis scans that block only (cheap, correct).
**Checked by.** 1: `regalloc_phi.c: ra_count_phi_copies_for_pred` passes the `cfg` of the caller, which also indexes `ssa->block_phis[sb]` by the same bound (lines 681, 747). 2: line 359.
**Tried.** Lines 356-357 (negative filter) never ran: the only caller is reached with `target_block`/`fallthrough_block`, both >= 0 (lines 791-793). Lines 362-363 never ran: `target_block == -1` is filtered at line 791. p3, p6, p7 exercised the single-block range.
**Open.** The negative and out-of-range branches are unreachable from the one caller; dead code.

## `ra_count_phi_copies_for_pred`

- hash: 499abdcb52
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Counts the phi operands in successor block `succ_filter` whose predecessor is `pred_block` and that need a copy; the JUMPIF-edge twin of `ra_collect_phi_copies_for_pred`.
**Needs.**
1. It agrees with `ra_collect_phi_copies_for_pred` (same successor, same pred, same `ra_phi_copy_needed`), else the buffer sized by `copies_per_block` is over- or under-filled or a copy is dropped.
2. `copies_per_block[b]` (all successors) equals target_count + fallthrough_count for a JUMPIF block.
**Checked by.** 1: lines 373-380 mirror lines 412-420 of the scan branch; the index branch (`succ_filter < 0`) is never used for the same (pred, succ) pairs as this count. Both call the pure `ra_phi_copy_needed`. 2: `regalloc_phi.c: ra_resolve_phis` lines 795-804 warn when lower; NOTHING for higher (count > collected would overflow `copies`).
**Tried.** Needs 2: p3_while_conds.c, p6_edges.c, p7_conds2.c (JUMPIF loop headers with a copy on the back edge and on the exit edge), p4_switch.c `h` (`continue` inside a loop with `if/else` chains): same at all levels, no desync warning. Higher-than-collected needs a phi that lists `pred` twice for the same successor; not constructible from C.
**Open.** The shortfall is only a warning ("expect wrong code"), so a desync is a known-by-design silent miscompile; which pass can retarget a JUMPIF while phis are live was not looked for.

## `ra_phi_out_instr`

- hash: 82f1ce101e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Returns the next zeroed instruction slot of the output stream, growing it by `out->grow` entries when full.
**Needs.**
1. `grow > 0` (else an infinite loop once full) — `ra_resolve_phis` sets it to `total_copies`, which is > 0 at that point (line 755).
2. New slots are zeroed, since writers set only some fields (line 452).
3. No pointer into `instrs` is kept across a call (the realloc moves it).
**Checked by.** 1: `regalloc_phi.c: ra_resolve_phis` line 756 after the `total_copies == 0` return at line 745. 2: line 452. 3: NOTHING; read: every writer dereferences the return value at once (lines 496-500, 810, 822-826, 843-846, 859), `term` points into the old `compact_instructions`, not into `out.instrs`.
**Tried.** Needs 2/3: p5_big.c (48 variables, two loop edges, 96 copies per edge) stayed under the initial capacity, so lines 449-452 (the growth) never ran; growth needs more than 16 cycle temps, and no cycle was ever formed.
**Open.** Growth path lines 449-452 untested by any program.

## `ra_phi_out_pool`

- hash: 600173e45d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.** Reserves `n` operand-pool slots for the rebuilt stream, growing the IR operand pool as needed, and returns the base index.
**Needs.**
1. `out->pool_wp` starts at the pool's used count (`iroperand_pool_count`), so slots do not collide with existing operands.
2. `tcc_ir_pool_capacity_for` returns a capacity >= needed or aborts (pool.c:24-25), so the loop ends.
3. `ir->iroperand_pool_count` is set to `pool_wp` afterwards, so the new slots become owned.
**Checked by.** 1: `regalloc_phi.c: ra_resolve_phis` line 768. 2: pool.c:22-28 (`tcc_error` above the maximum). 3: `regalloc_phi.c: ra_resolve_phis` line 888.
**Tried.** Needs 2/3: p5_big.c (192 copies = 384 slots reserved up front by `tcc_ir_pool_ensure`) — same; the growth lines 462-464 never ran because the up-front reserve covers 2*total + 3*extra.
**Open.** Growth needs cycle temps or desync; untested by any program.

## `ra_btype_stack_size`

- hash: b0201eb0f4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 8 for an INT64 or FLOAT64 btype, 4 for every other one: the frame bytes a phi cycle temp of that btype reserves.

**Needs.**  None beyond the types.

**Checked by.**  Lines 505-511.

**Tried.**  None: its only caller, `ra_create_phi_temp`, runs only on the phi-copy cycle path, which no program reached (see `ra_emit_scheduled_phi_copies`).

**Open.**  Not exercised. Whether a `_Complex` btype can reach a phi is unknown; it would get 4 bytes.

## `ra_note_vreg_type_for_btype`

- hash: 707cf52b8b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks the vreg's live interval as float/double or as 64-bit according to its btype; an invalid vreg or any other btype leaves things alone.

**Needs.**  None beyond the types.

**Checked by.**  Line 516 for the invalid vreg; lines 518-521 for the two families.

**Tried.**  None: single caller is `ra_create_phi_temp` (line 567), not reached.

**Open.**  In the live pre-RA mode the mark is redundant anyway: `ra_build_intervals` re-derives the type from the ASSIGN operands.

## `ra_record_stack_operand_min`

- hash: ec784968e1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Lowers `*min_offset` to the offset of a STACKOFF operand; any other tag does nothing.

**Needs.**  None beyond the types.

**Checked by.**  Lines 526-530.

**Tried.**  Ran in 12 programs (6 of 6 lines in `out/fields.c`, `out/arrs.c`, `out/nodiamond.c`, `out/sw2.c`, `out/cplx.c`), all "same".

**Open.**  Nothing.

## `ra_find_phi_spill_cursor`

- hash: 8ad7c9276b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the lowest frame offset anything in the function addresses (every LS interval's `stack_location` and every dest, src1, src2 and accumulator STACKOFF operand), so that a slot below it is free.

**Needs.**
1. The scan covers every frame offset the code will address.
2. Offsets are never positive (the minimum starts at 0).
3. The result is taken before any phi temp exists, and the cursor moves down from it.

**Checked by.**
1. Lines 536-539 (LS intervals) and 541-550 (the four operand slots of every instruction). NOTHING for a STACKOFF operand in another pool slot, and NOTHING for slots the linear scan assigns later (see Open).
2. Lines 529 and 535. NOTHING beyond that.
3. `regalloc_phi.c: ra_resolve_phis` (line 769, before the block loop).

**Tried.**  Lines 537-539 never ran (pre-RA the LS list is empty). Lines 541-552 ran in every program; `out/fields.c`, `out/arrs.c`, `out/sw2.c`, `out/cplx.c` cover 528-530: all "same".

**Open.**  Two things this group cannot settle.
- Its value is used only by the cycle breaker, not reached in 17 programs.
- It does not agree with the spill-base scan in `source/backend/generators/regalloc.c` (`compute_stack_layout`, about lines 859-893), which skips STACKOFF operands that carry a vreg. This one counts them. Where such an operand is the lowest, the cursor is below the spill base and a linear-scan slot could land on a phi temp slot. Only the post-RA mode (dead, see `ra_emit_scheduled_phi_copies`) would keep the slot, so this was not judged.

## `ra_create_phi_temp`

- hash: 2e0222f646
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Allocates a fresh TEMP vreg for a phi-copy cycle, reserves an aligned slot of the btype's width below the spill cursor, and gives the vreg an LS interval and an IRLiveInterval over [start, end], the temp pinned to that slot.

**Needs.**
1. The vreg allocation succeeded.
2. The slot is below everything else the frame addresses, and 8-byte slots are 8-aligned.
3. The type flags are set before `tcc_ir_vreg_type_get` reads them.
4. `ir->ls.intervals[last]` is the interval just added.
5. `end` is at least the position of the temp's last read.
6. The frame size accounts for the slot.
7. In pre-RA mode, the state left behind (LS interval with `r0 = -1`, `allocation.offset != 0`, `PREG_SPILLED`) misleads no pass before `ra_write_results` overwrites it.

**Checked by.**
1. Lines 559-560.
2. Lines 562-565, on top of `ra_find_phi_spill_cursor` Need 1.
3. Line 567 before 568-569.
4. Line 570; NOTHING for `tcc_ls_add_live_interval` appending unconditionally.
5. `regalloc_phi.c: ra_emit_scheduled_phi_copies` (615-616: `copy_count - emitted` copies remain, the save is the first).
6. NOTHING.
7. NOTHING.

**Tried.**  Not reached: 17 programs, none formed a phi-copy cycle.

**Open.**  Needs 6 and 7 are unjudged. `docs/plans/phi_optimization_completion.md` (line 250) reports zero cycle temporaries over the whole corpus, so the path may be unreachable from C.

## `ra_emit_scheduled_phi_copies`

- hash: da510a70f5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Emits the parallel copies of one predecessor edge as ASSIGNs in an order where no copy writes a vreg a pending copy still reads, breaking a cycle with a fresh temp.

**Needs.**
1. Every copy is emitted, or the compiler stops.
2. A copy is emitted only when its dest is no pending copy's source.
3. Breaking a cycle keeps the parallel semantics.
4. Each turn of the `!progress` branch makes at least one copy emittable, so the loop ends.
5. The temp's interval covers its reads.
6. Positions passed to the temp are indices of the rebuilt stream.

**Checked by.**
1. Lines 592 and 599-611; on a failed temp allocation lines 618-621 leave the rest unemitted with only an `RA_DBG`. `tcc_ir_vreg_alloc_temp` returns -1 only for a NULL `ir` (`source/ir/vreg.c:118-131`), and that it never stops at `ir_vreg_check_position` is NOTHING.
2. Lines 597-598, by vreg identity in pre-RA mode (`ra_phi_copy_dest_clobbers_pending_source`, 215-224).
3. Lines 614-636: the save copies `saved_src`, then `copies[ci].src_vreg` becomes the temp. `ci` is on a cycle when pending dests are distinct; with a duplicate dest the temp still breaks `ci`'s own dependence. Distinctness: `regalloc_phi.c: ra_collect_phi_copies_for_pred`.
4. NOTHING as a line: after 636 the temp is nobody's dest, so `ci` passes 597 on the next turn.
5. `regalloc_phi.c: this function` (615-616).
6. `regalloc_phi.c: ra_resolve_phis` (writes `out.instrs` in order); the remap at 995-997 leaves the temp's positions alone. In pre-RA mode intervals are rebuilt from scratch (968-984).

**Tried.**  Lines 598 and 606-637 never ran. `out/cswap.c`, `out/fswap.c`, `out/rot10.c`, `out/rot10ll.c`, `out/fields.c`, `out/gaps.c`, `out/inl.c`, `out/llmany.c`: conditional swaps and 3- and 10-way rotations of int, float, double and long long, inlined helpers; all "same". The IR shows why no cycle forms: SSA renaming gives every assignment its own temp (`T79 <-- T37`), so the copies of an edge are chains, never rings.

**Open.**
- The clobber branch and the cycle breaker are unexercised by any program here.
- The post-RA branch of the clobber predicate (lines 226-239 of the helper) and everything after line 984 of `ra_resolve_phis` is dead: the only call runs with `ra_phi_resolve_pre_ra_mode = 1` (`source/ir/regalloc_entry.c:3214-3219`).
- Line 618-621: if the temp allocation ever failed, copies would be dropped silently.

## `ra_build_live_regs_bitmap`

- hash: 7879891d27
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Rebuilds `ls.live_regs_by_instruction[k]`: a 16-bit mask of the core registers holding register-resident INT, LLONG, DOUBLE_SOFT and COMPLEX_FLOAT values live at instruction k, each value taken as the inclusive range [start, end] of its interval.

**Needs.**
1. The array covers every index a consumer reads.
2. No register-resident value of another type sits in a core register below 16.
3. Both halves of a 64-bit value get their bit.
4. [start, end] contains every instruction at which the value is live.
5. Instruction indices do not shift after the build.

**Checked by.**
1. Lines 1077-1080; `max_end == UINT32_MAX` falls back to the instruction count. Consumers bound-check (`arm-thumb-gen.c:2021-2022`, `2623-2624`).
2. Lines 1074-1075 and 1090-1091. NOTHING for the other types: COMPLEX_DOUBLE and COMPLEX_LDOUBLE are always spilled (`regalloc_scan.c:2377-2383`), and no VFP interval appeared in any program (soft float).
3. Lines 1094-1095.
4. Lines 1097-1102. True for a value live along one stretch of a loop-free CFG. A loop-carried value is also live in the header prefix before its start; `regalloc_entry.c:3720-3722` adds those bits by dataflow (`ra_refine_live_regs_accurate`), which gives up on a function with an IJUMP, SWITCH_TABLE or SWITCH_LOAD (`regalloc_phi.c`, start of that function). NOTHING for those functions.
5. `regalloc_entry.c:3730-3731`: dead copies are NOP'd in place (`ra_eliminate_dead_reg_copies`), not removed.

**Tried.**  For Need 4 in a function where the refine gives up: `out/sw1.c` (switch, eight loop-carried ints, long long divide, remainder and variable shifts), `out/ij1.c` (computed goto), `out/sw2.c` (switch with memset and memcpy), `out/late.c` and `out/llmany.c` (many 64-bit loop-carried values). All "same". Lines 1075-1076 and 1091-1092 never ran; 1083 (an empty mask) never ran.

**Open.**  Need 4 for switch and computed-goto functions is unproven; the dataflow's own comment says the interval model under-reports there, and no program has shown the scratch picker taking the register.

## `ra_coalesce_level`

- hash: cb589ee05e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 0 when TCC_NO_COALESCE is set, else the TCC_COALESCE level (2 by default).

**Needs.**  None beyond the types.

**Checked by.**  Line 1145. Ran in every program.

**Open.**  Nothing.

## `ra_co_ops`

- hash: f6dc5ea08f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Reports one instruction's defined vreg, if any, and its vreg uses in order src1, src2, MLA accumulator, and for a STORE-class op the dest (the address), unless that dest is the in-place register write of a promoted TEMP (full-width btype only), which is then the def.

**Needs.**
1. At most four uses, so `uses[4]` holds them.
2. Every vreg the instruction reads is reported as a use.
3. The in-place def is claimed only when the STORE is a register write, or the claim is in the direction that only lengthens liveness.
4. Immediates and NOPs report nothing.
5. No def is reported where the operand is really read.

**Checked by.**
1. Structure of 1159-1183: src1, src2, accumulator, dest, one each.
2. Same four slots as `ra_build_intervals` (`source/ir/regalloc.c:352-405`). NOTHING for a vreg in another slot.
3. Lines 1176-1179. This is stricter than `ra_build_intervals`, which also treats a promoted VAR dest (`regalloc.c:424-436`) and an INT8/INT16 TEMP dest (`regalloc.c:443-456`) as a def; here they stay uses. A use where the interval builder has a def only adds liveness, which is the safe side for the coalescer and for the dataflow of `ra_refine_live_regs_accurate`.
4. Lines 1156, 1160, 1163, 1168.
5. Lines 1180-1181: a STORE-class dest is a use unless 1176-1179 hold. For a non-store op the dest is a def even when `is_lval` is set, as in `ra_build_intervals`.

**Tried.**  `out/inl.c` ran all 22 lines, including the in-place def branch (inlined helpers writing their int and char parameters in place, in a loop with branches); `out/cswap.c`, `out/rot10.c`, `out/fields.c`, `out/arrs.c`, `out/gaps.c`: all "same".

**Open.**  The comment at 1150 ("matches `ra_build_intervals`' operand semantics exactly") is out of date: the two differ for VAR dests and narrow TEMP dests, in the safe direction.

## `ra_build_narrow_weights`

- hash: f96fad5ac9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For each SSA interval counts `narrow_uses`, the references from instructions the target can encode in 16 bits, which the linear scan uses as a hint to prefer r0-r7.

**Needs.**
1. A wrong count changes only the register choice, never the code's meaning.
2. The `iv_of` table (4 * max_vreg_pos entries) covers every vreg of the intervals and of the operands.
3. `narrow_uses` starts at 0 for every interval.
4. `iv_of` is freed.

**Checked by.**
1. Consumers are preference tests only (`regalloc_scan.c:2668`, `2766-2785`).
2. Lines 1194-1200 and the bounds test at 1223; vreg types are 1..3, so `4 * max_vreg_pos` is enough.
3. `source/ir/regalloc.c:1065` (`tcc_mallocz`).
4. Line 1228.

**Tried.**  29 to 31 of 33 lines in every program, all "same". Lines 1191-1193 (the pass disabled) and 1209-1210 (an indexed load or store) did not run in most.

**Open.**  With several intervals for one vreg only the last is counted (line 1200 overwrites); a hint inaccuracy, not judged.

## `ra_co_class_gapless`

- hash: 9bd908b0ed
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when the member intervals of a coalesce class, sorted by start, cover their union with no hole (a next start at most `reach + 1`), else 0.

**Needs.**
1. `root >= 0` and the `mnext` list ends.
2. The sort is by start.
3. "Adjacent by one" is the right test for the interval convention.
4. A 0 only costs a lost coalesce.

**Checked by.**
1. `regalloc_phi.c: ra_coalesce_graph` (2281-2284: roots with a member; lists are spliced at 2237-2238). With `root < 0`, line 1429 would read past a zero-byte allocation.
2. Lines 1419-1427.
3. Line 1432, against ends that `ra_build_intervals` sets to the last use position.
4. The caller skips the merge on 0 (2284-2285); nothing else reads the result.

**Tried.**  `out/rot10.c`, `out/rot10ll.c`, `out/gaps.c`, `out/arrs.c`, `out/sw2.c`, `out/inl.c`, `out/cplx.c`: 24 to 25 of 26 lines, all "same". `ok = 0` (1433-1434) never ran.

**Open.**  The caller's density test (2282: skip when the union is longer than the members' total) already rejects every class with a hole, since a hole shrinks the total below the union length. A 0 can therefore come only from a degenerate interval (`end < start`, a def with no use). The function is a second guard for that case alone.

## `ra_eliminate_dead_reg_copies`

- hash: 3b443f1322
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  After allocation, turns into NOP every ASSIGN whose destination is a TEMP that no instruction reads, repeating until nothing changes.

**Needs.**
1. Every read of a TEMP through src1 or src2 is seen.
2. The multiply-accumulate fourth operand is seen.
3. The address TEMP of STORE, STORE_INDEXED and STORE_POSTINC is seen.
4. No other op reads its dest operand (ASM_OUTPUT through a pointer, any op with an is_lval dest).
5. The removed ASSIGN is itself not a store: its dest is not is_lval.
6. The removed ASSIGN has no other effect: its source is not a volatile access.
7. The destination is not readable by a route that names no vreg (address taken, frame slot).
8. The map index is unique per (type, position) and in bounds.
9. NOPing keeps branch targets valid, including entries not listed as predecessors.
10. Allocation, bitmaps and later passes stay valid with the definition gone.

**Checked by.**
1. regalloc_phi.c:149-154
2. regalloc_phi.c:155-158 (tccir.h: tcc_ir_op_is_mac)
3. regalloc_phi.c:160-163
4. ASM_OUTPUT only: tccasm.c emits an ASM_INPUT read marker for a deref output (addr_read). Other ops: NOTHING
5. NOTHING (lines 171-182 never test tcc_ir_op_dest_is_lval; ra_def_temp_of in regalloc_entry.c does)
6. NOTHING
7. regalloc_phi.c:174 limits to TEMP; that a TEMP is never address-taken is only the comment's claim (an LEA would count as a src1 read, line 150)
8. regalloc_phi.c:123-128, 133, 138, 177
9. regalloc_phi.c:182 keeps the slot; the function is flow-insensitive, so hidden entries do not matter
10. regalloc_entry.c: runs after ra_build_live_regs_bitmap and ra_refine_live_regs_accurate; ra_repair_incomplete_calls and the remat passes after it were not checked

**Tried.**  The removal itself (lines 182-183) ran in NONE of the judged programs, so no "same" says anything about 4-7.
- 4/5: v.c asm "=r"(*d) output plus `*d += i`: same.
- 5: no producer of an ASSIGN with an is_lval dest was found or searched for exhaustively.
- 6: v.c discarded and unused volatile reads in loops and branches: the loads stayed in the -O1/-O2 disassembly (out/v2.c, tree binary).
- loops with exit phis, switch, goto out of loop: d1.c same.
- 64-bit and double carried values, pointer phis, computed goto: d2.c same.
- setjmp, nested loops, asm "+r": d3.c same.
- d1-d3 with TCC_DISABLE_PASS=ssa:dce,ssa:dce:phi_cycles,dce: same, removal still not run.
- gen_c.py seed 198468 switch (named in the comment), seed 11 switch, combo 77, longlong 78, float 80: same, removal not run.
- e1.c dead values in nested loops, also with ssa:phi_simplify,ssa:dce off: same, removal not run.

**Open.**
- Weak: the code that rewrites hardly ran (never). No input was found that leaves a dead ASSIGN at this point; the seed in the comment no longer does with today's gen_c.py output.
- Whether any producer can reach 5 or 6 is unknown. Adding `!dest_is_lval` and a volatile-source test would be cheap.
- Seen on the way, not this function: the tree's armv8m-tcc binary (dated Dec 6) rejects valid out/ro.c at -O0 and -O1 with "writing through 'd', which may hold a read-only value"; the judge's build accepts the same code (out/ro_full.c: same), so the binary may just be stale.

## `ra_collect_phi_copies_for_pred`

- hash: 5fbab0b9d1
- status: draft
- report: switch-table-phi-copy-lost.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Fills `copies` with one (dest, src, btype) per needed phi operand whose predecessor is `pred_block`, for the
successor `succ_filter` or for all successors (-1), and returns the number.

**Needs.**
1. `copies` has room for every entry written.
2. The pred index lists the same operands, with the same filter, as a scan of `ssa->block_phis`.
3. `pred_block` / `pred_block` fields and the CFG still describe the current instructions (no retargeting under live phis).
4. A succ-filtered call names the successor the caller places the copies on.
5. With -1, all returned copies may run on every outgoing path of the block (dests dead on the other edges, not read by the terminator).
6. Each copy's btype is as wide as the value.
7. Skipping an operand (`vreg < 0`, invalid vreg, no dest interval) is only done where no value is needed.

**Checked by.**
1. regalloc_phi.c:688-689 and 376-379 count with the same predicate as 397/414 (pre-RA it has no side effects).
2. regalloc_phi.c:288-294 against 412; both walk blocks, phis, operands in one order.
3. NOTHING here; regalloc_phi.c:799 only warns, and only for JUMPIF (open: guard-collapse-cleanup-under-switch-table.md).
4. regalloc_phi.c:789-793, 828, 859 (target block, and b + 1 for fall-through); ssa.c:159-164 excludes asm goto and IJUMP.
5. NOTHING for SWITCH_TABLE: hit, switch-table-phi-copy-lost.md.
6. regalloc_entry.c:3150 (propagates 64-bit and FP types from phi nodes before the call).
7. regalloc_phi.c:262, 270, 412: not verified that no live phi has such an operand.

**Tried.**
- 5: out/g.c hit. out/a.c, b.c, c.c (case stubs `goto top`), d.c, e.c, h.c: same.
- 6: out/s.c (64-bit and double swaps, 3-way rotation in a loop): same.

**Open.**  The post-RA path (regalloc_phi.c:274-285) is unreachable: the only caller sets pre-RA mode
(regalloc_entry.c:3214). A clobbered switch index (the index being the phi dest) was not reproduced (out/h.c).
Conditions 3 and 7 were not attacked. Line 398 never ran in the judged programs.

## `ra_emit_phi_copy`

- hash: 453761efe7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Appends `ASSIGN dest_vreg <- src_vreg`, both plain register operands of `copy->btype`, to the rebuilt stream (and, if given `records`, notes the source and index).

**Needs.**
1. Both operands name exactly the copy's vregs, with no lval, local or immediate meaning.
2. `btype` is wide enough and of the right class for every bit of the value on this edge.
3. Dropping `is_unsigned` does not change how a narrow value is moved, spilled or reloaded.
4. Dropping `is_complex` (and a STRUCT's ctype index, left 0) loses nothing: no complex or aggregate value reaches a phi.
5. The two pool slots are free, inside the capacity, and not handed out again; `operand_base` can hold the index.
6. The instruction slot is inside the array and every field of the quad that matters is set or zero.
7. When used post-RA, every emitted copy is recorded with its final index (none lost to the limit of 512).

**Checked by.**
1. 475-477, 481-483; regalloc_phi.c: ra_resolve_phis gets only vreg >= 0 operands (`phi->operands[pi].vreg < 0` is skipped).
2. NOTHING here (478, 484 take `phi->btype`); ssa.c:241 takes the last non-INT32 def btype of the VAR; regalloc_entry.c propagates 64-bit and FP types to the vregs.
3. NOTHING
4. NOTHING
5. 461-468 (capacity, pool_wp); ra_resolve_phis writes pool_count = pool_wp at the end; pool.c:24 bounds the size.
6. 446-453, 497-500.
7. NOTHING for the limit (490 drops silently); not reachable today: the only caller of ra_resolve_phis (regalloc_entry.c:3217) is pre-RA and passes records == NULL.

**Tried.**
- 2: swaps and rotations of long long, double, float, int; mixed-width defs of int/long long/_Bool/function pointers (`out/swap.c`, `out/mix.c`): same.
- 3: rotations of unsigned char, unsigned short, signed char, short, up to 28 live values (`out/narrow.c`, `out/spill.c`): same.
- 4: swaps of _Complex float/int/short/double, whole-value uses only too (`out/cplx2.c`, `out/whole.c`); small structs (`out/st.c`): same. The -O1 dump of whole.c shows the complex locals kept in stack memory, so these runs did not put a complex phi through this function (attacked, not guarded).
- `out/cplx.c`, `out/cc0.c`, `out/red.c` are `o0`: each passes `_Complex short` / `_Complex signed char` parameters, the open
  docs/bugs/complex-narrow-int-argument-size-differs-caller-callee.md, not this function. The same bodies with the values
  built from volatile globals instead of parameters match the hosts at -O0 and -O1 (`out/red2.c`, `out/cc0b.c`, run at verification).

**Open.**
- Lines 491-493 never ran (dead while phi resolution is pre-RA only).
- Whether any complex or STRUCT-typed VAR can be promoted was not proven from ssa.c.
- Where the copies are placed (IJUMP, switch table, asm goto edges) belongs to ra_resolve_phis and was not reviewed.
- The device build's 16-bit `operand_base` (TCC_IR_SMALL_QUAD) was not checked against TCC_IR_POOL_MAX_SLOTS.

## `ra_phi_pred_index_build`

- hash: 725a1804bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Buckets every phi operand that has a value and a predecessor in range by that predecessor, in block, phi, operand order, for `ra_collect_phi_copies_for_pred` with no successor filter.

**Needs.**
1. `off` has nb+1 zeroed slots for the prefix sum.
2. Every bucket index is in [0, nb).
3. The counting and filling loops select the same operands.
4. The index selects the same operands, in the same order, as the unindexed scan.
5. A bucket never yields more copies than the caller's `copies_per_block[b]` buffer holds.
6. `ssa->block_phis` has nb entries and `pred_block` uses this CFG's numbering.
7. Phi nodes and operands are neither changed nor freed while the index is in use.
8. `pred_block` of each operand is still a real predecessor of the phi's block.
9. A (phi, predecessor) pair yields at most one copy, even with duplicate CFG edges (otherwise a swap in the scheduler may never progress).
10. Putting all successors' copies at the end of the predecessor is safe: no copied-to phi dest is read by the terminator or on another outgoing edge.

**Checked by.**
1. regalloc_phi.c:300, 311-312
2. regalloc_phi.c:291
3. regalloc_phi.c:307, 326 (same helper; nothing between changes the phis)
4. regalloc_phi.c:291 matches 412; loop order 304-306 matches 408-411
5. regalloc_phi.c: ra_resolve_phis counts with the same filter plus `ra_phi_copy_needed`, which is repeated at 397
6. regalloc_entry.c: caller passes the cfg that goes with `ssa` (not traced through every pass); nothing here tests it
7. regalloc_phi.c: ra_resolve_phis frees the index before it frees the phis
8. NOTHING (only the JUMPIF path warns about a shortfall; the no-filter path trusts `pred_block`)
9. ssa.c:1156 fills only the first matching pred slot; the others keep vreg -1 and are dropped at 291. Passes that rewrite operands later were not checked
10. ssa.c:159-164 (no SSA with asm goto, IJUMP, SETJMP); JUMPIF has its own edge-split path. For SWITCH_TABLE: NOTHING

**Tried.**
- 8: no program aimed at it; it depends on CFG-editing SSA passes.
- 10: sw1.c, sw2.c (switch cases `goto head`, loop value read on an exit case): same; the dump of sw2 shows each case keeps its own stub block, so the copies are not on the switch block.
- 10: sw3.c, sw4.c (switch latch with `continue`/`break`, old value as index, swap): same.
- 10: duff.c (case labels inside a loop), hole.c (case fall-through joins, table holes): same.
- 9: multi.c (several cases to one block with a swap), swap.c (64-bit phi cycles): same.

**Open.**  Condition 10 for SWITCH_TABLE is attacked, not guarded: it would need a table target that dominates the switch block (a pass that retargets table entries, e.g. if_convert.c or bool_diamond_branch.c, was not driven there). It is not shown that any program put copies before a SWITCH_TABLE. Line 316 (no candidates) never ran. Library setjmp (returns_twice calls) was not tried.
