# source/opt/ssa/cfg/dup_diamond.c

## `dd_collect_arm`

- hash: 37d9b1de0a
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns the indices of the real instructions of one arm block (`n`), or -1 when the arm holds
something a matched arm may not hold, and returns 0 for an arm that is only NOPs and its closing jump.

**Needs.**
1. `bb->start_idx..bb->end_idx` is exactly the arm's instruction range.
2. Every instruction kept is a pure op, a plain load or a whole VAR-slot store: no call, branch, return,
   asm, VLA, setjmp, flag use, volatile access, post-increment or side-table annotation.
3. At most `DD_MAX_ARM` instructions are kept, so `out` is not written past its end.
4. A `JUMP` kept out of the list (the one at `end_idx - 1`) really goes to the diamond's join, and the arm
   has no other way out.
5. A NOP skipped inside the arm cannot be entered from outside the arm, so the instructions before it
   always run.

**Checked by.**  1: `dup_diamond.c: 266` (`dd_match_arm` hands it `&cfg->blocks[...]`).  2: 242
(`dd_arm_op_ok`).  3: 242 (`n >= DD_MAX_ARM` before `out[n++]`).  4: NOTHING here; `dd_arm_reaches`
(`dup_diamond.c: 59-73`, called from `dd_diamond_at`) requires the last real instruction to be a JUMP to
`blocks[join].start_idx`, or a fall-through with `end_idx == join.start_idx`, and `num_succs == 1`.
5: NOTHING here; `dd_arm_reaches` requires `num_preds == 1` with `preds[0] == head`, and
`dd_diamond_at: 110` rejects a block a computed goto may enter.

**Tried.**  w1/w2/w3/w4/w5/w6/w8/t1/t3 fired with arms of 1-3 instructions and were judged "same";
b1/b2/b3/v2/v3/v5/v6/v13 did not reach it.  No program made the pass keep a JUMP that left the join.

**Open.**  Nothing.

## `dd_add_var_pair`

- hash: 9a2b534dfc
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Records `w` (a VAR written by diamond 2's arm) as the partner of `v` (the VAR diamond 1's
arm writes at the matching place) and returns 1, or returns 0 when the pair is already recorded
differently, is full, or names the same VAR twice.

**Needs.**
1. A VAR pairs with exactly one partner on each side.
2. The two sides are not the same VAR.
3. At most `DD_MAX_OUT` pairs.
4. A new `w` is not already recorded as some pair's `v`, and a new `v` is not already some pair's `w`.
5. Both stores have the same btype.

**Checked by.**  1: 251-253.  2: 254 (`w == v`).  3: 254.  4: NOTHING here; `dd_vars_ok: 416-419`
rejects a write to `v[k]` outside diamond 1's arms and a write to `w[k]` outside diamond 2's.  5: the
caller, `dd_match_arm: 279`.

**Tried.**  t4 (the first diamond's VAR overwritten between the two tests) did not fire, so a crossed
pair never reached `dd_vars_ok`.

**Open.**  Nothing.

## `dd_match_arm`

- hash: cb59859237
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when diamond 2's arm `b2` holds the same instructions, in the same order, with
equivalent operands as diamond 1's arm `b1`, and records either the VAR pair or the TEMP pair each
instruction defines.

**Needs.**
1. Both arms hold the same number of real instructions and the same opcode at each place.
2. Every source operand of `q2` is the same value as the operand of `q1` at the same slot.
3. A VAR-slot store in `q2` meets a VAR-slot store in `q1` of the same btype.
4. A TEMP dest in `q2` meets a TEMP dest in `q1`, neither is an lvalue, both have the same btype, and
   both have exactly one definition in the whole function, so the definition is this instruction.
5. The dest operands agree in everything else that changes the value: `is_unsigned`, `is_complex`,
   `tag`, `aux`, `is_param`.
6. At most `DD_MAX_ARM * 2` TEMP pairs.
7. Diamond 2's arm TEMPs are not read outside diamond 2's arms and its join phis, and the VAR pairs are
   written only by their own arms.

**Checked by.**  1: 267 and 271.  2: 273-275 (`dd_operand_equiv`, which compares tag, `is_lval`,
`btype`, `is_complex`, `is_unsigned`, `is_param`, `aux` and `imm32`).  3: 278-282.  4: 283-286.
5: NOTHING: 283-286 compares only `is_lval` and `btype`.  6: 286.  7: `dd_arm_temps_local` and
`dd_vars_ok`, both called by `dd_try: 512-513`.

**Tried.**  5: n1 (a `(unsigned char)` and a `(signed char)` load of one address in the two diamonds)
and n2/n3 (the same with a register source) did not fire: tcc writes the two extensions as different
opcodes (`UBFX` against `SBFX`, or `LOAD` against `LOAD`+`UBFX`), so 271 already separates them;
n4 (`_Complex double` against `double`) fired but tcc had already reduced the complex read to one real
load, judged "same".  `tag` on a dest: no program produced a TEMP dest that is not `IROP_TAG_VREG`.

**Open.**  5 stays open: a pair of arms whose only difference is `is_unsigned` or `is_complex` on a
dest would be merged.  I found no C that produces it; a hand-built IR test would.

## `dd_phi_operand`

- hash: 68325c7675
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns the vreg a phi takes on the edge from `pred`, or -1 when the phi has no operand for
that predecessor.

**Needs.**  `pred` is a real predecessor of the phi's block, and a phi has at most one operand per
predecessor.

**Checked by.**  The callers: `dd_diamond_at: 107` requires the join to have exactly two predecessors
and `dd_arm_reaches` requires both arms to end in it, and `dd_match_phis: 316` rejects a phi whose
`num_operands` is not 2.

**Tried.**  none needed.

**Open.**  Nothing.

## `dd_vreg_equiv`

- hash: 20c242a988
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when the vreg `v2` read in diamond 2 is the same value as the vreg `v1` read at
the matching place in diamond 1.

**Needs.**
1. Both are real vregs.
2. `v2` is a mapped arm TEMP and `v1` is its partner, or both reach one stable root through
   same-width TEMP copies.
3. `v1` is not already the partner of another TEMP, and `v2` is not mapped to anything else.
4. The two operands agree in btype and in the other value flags.

**Checked by.**  1: 304.  2 and 3: 306 (`dd_operand_equiv: 175-182`).  4: NOTHING: 306 builds both
operands with `IROP_BTYPE_INT32`, so the comparison inside `dd_operand_equiv` is vacuous here; the
phi's own btype is compared by the caller (`dd_match_phis: 320`), and a TEMP's btype by
`dd_match_arm: 285`.

**Tried.**  w1/w2/w3/w4/w5/w6/w8/t1/t3 fired with phi operands that are arm TEMPs or loop-header phis
and were judged "same".

**Open.**  4: the btype of the phi *operands* is never compared, only that of the phis themselves.

## `dd_match_phis`

- hash: 3a017a9dc6
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when every phi at diamond 2's join is matched by a phi of the same btype at
diamond 1's join over the matching arms, and records the pairs; the join's phis are then replaced by
the first join's.

**Needs.**
1. Every phi at `d2->join` is matched; none may be left.
2. Each has exactly two operands, one for each of diamond 2's arms.
3. The operand from `d2->arm[k]` is the same value as the operand of the matching phi from
   `d1->arm[side[k]]`.
4. The matching phi has the same btype and two operands.
5. `p2->dest_vreg` is defined only by this phi, at `d2->join`, and all its uses can be replaced;
   the phi's use lists are consistent.
6. The matching phi's dest is defined only by that phi, at `d1->join`.
7. `d1->join` dominates every use of `p2->dest_vreg`, so the replacement value is the same there.
8. At most `DD_MAX_OUT` pairs.

**Checked by.**  1: the loop over `block_phis[d2->join]` (314).  2: 316.  3: 322-323.  4: 320.  5: 327-328.
6: 331.  8: 327.  7: NOT tested here; it follows from the shape `dd_diamond_at` accepts (the join's only
predecessors are the arms, whose only predecessor is the head, so the head dominates the join and
every use of a phi defined there).

**Tried.**  w2 (both diamonds inside a loop, the second join's phi feeding the next iteration), w3
(three diamonds) and v7 (the loop-carried value read at the top of the loop) were judged "same".

**Open.**  Nothing.

## `dd_arm_temps_local`

- hash: 60845d690b
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when every TEMP that diamond 2's arms define is read only inside those arms or by
a phi at diamond 2's join.

**Needs.**
1. `m->from[i]` has a vinfo entry.
2. A phi use is at `d2->join`, and that phi is one of the matched ones.
3. An instruction use lies in `d2->arm[0]` or `d2->arm[1]`.

**Checked by.**  1: `dd_match_arm: 285` (`ssa_opt_def_total` answers 0 for a NULL vinfo, so the match
fails first).  2: 347-350 for the block; the "matched" half is `dd_match_phis` (all join phis must
match).  3: 352-354.

**Tried.**  w1/w2/w3/w6/t1/t3/v7/v9 fired with arm TEMPs feeding join phis or the arms only, judged
"same".

**Open.**  Nothing.

## `dd_middle_ok`

- hash: 05e68e8a41
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when nothing between the two tests calls, branches, returns, runs asm, touches
volatile memory or writes memory, apart from a whole store to a plain VAR slot and a register-only TEMP
definition.

**Needs.**
1. The range `[lo, hi)` is every instruction between the two tests.
2. No memory write reaches memory that diamond 2's arms load.
3. A store allowed as a "register-only TEMP def" really writes a register.
4. A frame write that is not a whole non-address-taken VAR slot is rejected.
5. Nothing between the tests changes a value the second test or the second arms read.

**Checked by.**  1: the caller, `dd_try: 507` (`blocks[d1->join].start_idx` to `d2.test`; the arms
before it are covered by `dd_arm_op_ok` and `d1->jif` is the head's last instruction by
`dd_diamond_at: 84`).  2: 377 with `allow` from 367-375.  3: 373-375, but see Open.  4: 371-372 plus
`IR_HZ_DEST_LVAL`, which `DD_HZ_READS` does not mask, so a frame write that fails `dd_var_slot` or
`dd_var_ok` is still a hazard.  5: `dd_param_scan` for a PARAM, `dd_stable` for a TEMP.

**Tried.**  v2 (an address-taken local written between the tests while the arms load through a pointer
to it), v3 (a global written), v13 (another pointer written), v5/v6 (volatile), and the repo's
`caps_around_store` lock: none fired.  t3 (a write to an unrelated VAR) fired and was judged "same".

**Open.**  3: 373-375 tests `!d.is_lval && !irop_is_llocal(d)` but not `!irop_is_local(d)`, which
`regalloc_phi.c: 1176` requires before it calls a STORE's dest an in-place register definition.  A
STORE whose dest is a STACKOFF operand carrying a TEMP vreg with `is_lval` clear would pass here and
be a frame write.  No C I wrote produced one.

## `dd_vars_ok`

- hash: 566bab37ea
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1 when each VAR pair is a plain, whole, single-width object that only its own
diamond's arms write, and every read of diamond 2's VAR lies in a block diamond 2's join dominates.

**Needs.**
1. Both VARs are not address-taken, volatile, complex or struct, and agree in float/double/llong.
2. Every operand that names either VAR is a whole direct access to that VAR's own slot at the store's
   btype, and no `LEA` or asm marker names it.
3. A write to `w[k]` is a VAR-slot store in diamond 2's arms, a write to `v[k]` one in diamond 1's.
4. Every read of `w[k]` is in a block dominated by `d2->join`, so `v[k]` holds the value there.
5. `v[k]` has a value at every point `w[k]` was read, on every path.
6. No static chain is set up in the function.
7. The scan sees every instruction.

**Checked by.**  1: 390 and 394.  2: 413-414.  3: 416-419.  4: 420-421.  6: 402.  7: 397 bounds the
scan by `next_instruction_index`.  5: NOTHING.  It holds because `dd_add_var_pair` is called for both
arms, so both arms write `v[k]`; it is not tested.

**Tried.**  t4 (`mask = hash` between the two tests, so `v[k]` is overwritten and would not hold
`w[k]`'s value) did not fire: 416-419 rejected it.  t1 (the same write, folded away earlier) fired and
was judged "same", as did t3.

**Open.**  5: a pair whose VAR is written in only one arm of diamond 1 would read an uninitialised VAR
on the other path; the source program reads an uninitialised `w[k]` there too, so I could not build a
defined program.  7: an instruction past `cfg->num_instrs` is neither checked nor renamed.

## `dd_rename_var_reads`

- hash: a0e977e58f
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Rewrites every operand outside diamond 2's arms that names a VAR of diamond 2 into the
matching VAR of diamond 1, with diamond 1's frame offset.

**Needs.**
1. Every operand naming `w[k]` outside diamond 2's arms is a whole direct access to `w[k]`'s slot, so
   the new vreg and offset describe the same access to `v[k]`.
2. Diamond 2's arms are skipped, so their stores to `w[k]` are not renamed.
3. No operand outside those arms *writes* `w[k]`.
4. The scan sees every instruction.
5. No phi operand names `w[k]`.

**Checked by.**  1: `dd_vars_ok: 413`.  2: 438-440.  3: `dd_vars_ok: 416-419`.  4: 433, the same bound
as `dd_vars_ok: 397`.  5: NOTHING: the scan walks instruction operand slots only.

**Tried.**  t0/t1/t3 renamed `V3` to `V1` in one `LOAD` and were judged "same".  I found no program in
which a VAR vreg is a phi operand.

**Open.**  5: whether a VAR vreg can be a phi operand was not established from the tree.

## `dd_try`

- hash: a01afbb4f4
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns 1, after applying the merge, when the diamond at `d1->join` tests the same value
with the same or the inverted condition, has the same arms, and produces the same results.

**Needs.**
1. `d1->join` is the head of a second diamond that shares no block with `d1->head`.
2. The two tests are the same opcode on equivalent operands, neither carries a side-table annotation,
   and the branch tokens are equal or inverses.
3. Nothing between the two tests changes memory or a value the second diamond reads.
4. The arms match pairwise under the sense of 2.
5. The second diamond's outputs (join phis and VARs) are matched, and at least one exists.
6. `m` starts empty for this attempt.
7. The two diamonds run in the same iteration of any enclosing loop.

**Checked by.**  1: 489 (`dd_diamond_at`, which also requires the arms to have one predecessor and the
join two).  2: 492 and 494-506.  3: 507.  4: 509-511.  5: 512-513.  6: 503.  7: NOT tested; it follows
from `dd_diamond_at` (`d1->join` has exactly the two arms as predecessors, so no back edge enters
between them).

**Tried.**  w2 and v7 (a loop around both diamonds), w3 (three diamonds: the third stays), judged
"same".

**Open.**  Nothing.

## `dd_param_scan`

- hash: 120d47cc6b
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Marks every parameter that any instruction defines, whose address a `LEA` takes, or all of
them when the function sets up a static chain, so that `dd_stable` calls the others unchanged.

**Needs.**
1. `param_mut` holds `nparam` bytes.
2. Every way a parameter's value can change without a defining instruction of its own is marked: a
   write to its slot, a write through its address, a nested function's chain, an inline asm operand.
3. A parameter that is not marked really is unchanged between the two tests.

**Checked by.**  1: `ssa_opt_dup_diamond: 544-545`.  2: 523-526 (chain), 527-531 (any op with a dest
naming the PARAM, which covers a slot store and a store through a pointer held in it), 528-529 (`LEA`).
3: follows from 2 for the region between the tests, because `dd_middle_ok` and `dd_arm_op_ok` reject
every call, asm and pointer store there.

**Tried.**  v8 (`x = x * 3` between the tests, x a parameter) did not fire.  An address taken by an
`ASSIGN` from a stack address rather than a `LEA` would be missed (put.c: 32-40 knows that encoding);
no program produced one, and it would not matter while the middle rejects calls and pointer stores.

**Open.**  Nothing.

## `ssa_opt_dup_diamond`

- hash: a3c63b1823
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Runs `dd_try` for every block that starts a diamond and returns how many merges it applied.

**Needs.**
1. A CFG with at least seven blocks, block phis and an instruction-to-block map exist.
2. `param_mut` is allocated for `nparam` parameters and freed.
3. After a merge the use-def chains describe the new IR before the next attempt.
4. After a merge the CFG and the dominator tree still describe the IR.

**Checked by.**  1: 541.  2: 544-545 and 555.  3: 552 (`tcc_ir_ssa_opt_rebuild`).  4: NOTHING: only
the chains are rebuilt, and `dd_apply` leaves the CFG untouched.

**Tried.**  w3 (three diamonds in a row): the second attempt at the merged diamond is stopped by 492,
because `dd_apply` NOPed its test.  The CFG keeps the removed edge, which only weakens
`tcc_ir_cfg_dominates`, so 4 is conservative.

**Open.**  4: a second merge in the same call works on a CFG whose blocks are NOPs.

## `dd_apply`

- hash: 1506b0f38d
- status: draft
- report: dup-diamond-var-rename-misses-src1-of-destless-op.md, inline-param-copy-forwards-conditional-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.** Replaces the second diamond's join phis and stored VARs by the first's, then NOPs its test, branch and arm
bodies, leaving the fall-through arm as the only path.

**Needs.**
1. Every use of a replaced phi2 result is rewritten (instruction operands and phi operands).
2. Every read of a renamed VAR W is rewritten to V.
3. V holds W's value at each such read.
4. phi1's result is available and unchanged at every former use of phi2's result.
5. No value defined in the deleted arms is read after the deletion.
6. The deleted arms are entered only from the head (no label, asm goto or switch entry).
7. Nothing outside the diamond reads the flags set by the deleted test.
8. With the branch gone, the head falls into arm[0], which reaches the join, and arm[1] is dead.
9. Phi lists and use chains stay consistent. Later matches tolerate the stale CFG.

**Checked by.**
1. dup_diamond.c: dd_match_phis (`ssa_opt_can_replace_all_uses`); rewrite.c handles src1, src2, MLA accum and STORE
   base. Other fourth-operand ops with a vreg accumulator are formed only in `ra:` passes.
2. NOTHING: lines 443-449 use the wrong pool offset for ops without a destination (report 1, hit).
3. dup_diamond.c: dd_vars_ok (writes only in own arms, reads dominated by join2), dd_match_arm, dd_middle_ok.
4. dup_diamond.c: dd_diamond_at (join1 has two predecessors and is head2).
5. dup_diamond.c: dd_arm_temps_local, dd_match_phis (every join2 phi must match), dd_vars_ok.
6. dup_diamond.c: dd_arm_reaches (one predecessor), dd_diamond_at (`label_block`).
7. NOTHING seen: arms reject flag readers via dd_arm_op_ok; no test covers readers at or after join2.
8. dup_diamond.c: dd_diamond_at (arm[0] is the block of jif+1), dd_arm_reaches.
9. dd_match_phis (`opt_dsl_phi_metadata_valid`), caller's `tcc_ir_ssa_opt_rebuild`; the stale CFG only has extra edges.

**Tried.**
- 7: no program aimed at it; the front end emits a new compare for each branch.
- 1, 4: phi results carried round loops, inverted condition, three phis, four chained diamonds (d.c, f.c): same.
- 3: 64-bit and double results, a middle read of V, volatile loads (e.c, g.c): same; these mostly took the phi path.
- 3: VAR path with printf arguments and a loop (k.c f): same, probably renamed by the neighbouring-slot accident.
- 6: computed goto into the second diamond's arm (f.c jumpin): same (attacked, not shown to reach the guard).
- k.c as a whole is a hit: its `g` output (-Os) is report 1 (reduced to gg.c), its `k` output (-O1 up) is report 2
  (reduced to kk.c, kk2.c); par.c is report 1. c.c (signed overflow) and p.c (link error) are invalid programs.

**Open.**
- Line 469 never ran: phi2 entries are collected in list order, so each is at the list head when removed.
- `asm goto` and switch entries into the arms were not tried.
- The `opt_dsl_phi_remove` and `ssa_opt_replace_all_uses` results are ignored; both are pre-checked by the matcher.
- Report 2 is in another function (inline_param_copy), found while building programs for this one.

## `dd_last_real`

- hash: ef51a2fa09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the last non-NOP instruction in [lo,hi], or -1.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  none (trivial)

**Open.**  nothing

## `dd_annotated`

- hash: 999cf4ed60
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Nonzero when a side table (barrel shift, shift64 dead half, zero-half64, bfi) annotates q, so q must not be matched or copied.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  none (trivial)

**Open.**  nothing

## `dd_arm_reaches`

- hash: 7d8e960ef4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Block x is entered only from head and leaves only to join, by a JUMP to join or by fall-through to join.

**Needs.**  1. x has one pred (head), one succ (join)
2. no phi at x
3. last real op is a JUMP to join, or a non-block-ending op with x falling into join

**Checked by.**  1. lines 64; 2. lines 66-67; 3. lines 69-73 (JUMP target compared to join start, ENDS_BLOCK rejected, fall-through compared by end_idx)

**Tried.**  p1.c (two same-test diamonds) ran 11 of 14 lines; arms of ordinary if/else accepted correctly.

**Open.**  Hidden entries to x are not looked at here; the caller checks label_block for the four blocks. A switch table or asm goto entry is covered only through num_preds. No program built.

## `dd_diamond_at`

- hash: a33e4b51f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recognises block b as the head of an if/else diamond (CMP or TEST_ZERO + JUMPIF, two single-entry arms into a join with two preds) and fills d.

**Needs.**  1. b ends in JUMPIF with 2 succs, the op before it a CMP/TEST_ZERO
2. target and fall-through are distinct, valid, block starts
3. both arms reach join and join has exactly 2 preds
4. no computed-goto entry into b, arms or join

**Checked by.**  1. lines 81-91; 2. lines 92-102; 3. lines 104-108 and dd_arm_reaches at 113; 4. lines 110-112 (label_block)

**Tried.**  p1.c: reached the accepting path. p2.c (double and float compares): rejected at 91, because the float compare is not CMP, so the NaN complement of < and >= cannot be reached.

**Open.**  asm goto and setjmp re-entry are not covered by label_block as far as seen here; setjmp is kept out by the call hazard in dd_middle_ok and dd_arm_op_ok. Not tried with a program.

## `dd_param_stable`

- hash: 7ece4a7047
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the PARAM is below nparam and never written or LEA'd in the function.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  none (trivial)

**Open.**  nothing

## `dd_stable`

- hash: e78e45e83a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vr has one value for the whole function: an unmodified PARAM or a TEMP with exactly one def (phi counted).

**Needs.**  1. PARAM: never written, LEA'd, no SET_CHAIN
2. TEMP: ssa_opt_def_total == 1
3. VAR and others: not stable

**Checked by.**  1. dd_param_stable and dd_param_scan (dup_diamond.c: ssa_opt_dup_diamond); 2. line 128 with def_total (counts the phi def); 3. line 126

**Tried.**  p1.c ran the PARAM path only; TEMP path not reached by a judged program.

**Open.**  A TEMP defined once in a loop body and read in both tests: not built, since TEMPs are not live across iterations except through phis. A param changed through an escaped pointer: needs a LEA, which dd_param_scan counts.

## `dd_root`

- hash: 903d5b725b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows up to 8 same-width TEMP ASSIGN copies to the stable value they copy.

**Needs.**  1. every hop is stable and a TEMP
2. the defining op is a plain ASSIGN with no side annotation
3. source is a direct vreg, not lval/local/llocal, same btype as dest

**Checked by.**  1. lines 136, 147; 2. line 142; 3. lines 146-147

**Tried.**  NOTHING for sign: btype equality ignores the unsigned flag of the copy. But dd_operand_equiv compares the flags of the two operands themselves, and all roots are the same register, so extension at the read is the same on both sides. No program found a difference.

**Open.**  Chain longer than 8 stops early and gives a different root, which only loses a match. TEMP copy of a PARAM that is also written: dd_stable(sv) rejects it.

## `dd_mapped`

- hash: 45e8892eb8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps an arm-2 TEMP to the arm-1 TEMP it was paired with, or -1.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  none (trivial)

**Open.**  nothing

## `dd_operand_equiv`

- hash: e57e5f39af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when operand o2 of diamond 2 reads the same value as o1 of diamond 1: equal flags and immediates, and vregs that are mapped to each other or share a stable root.

**Needs.**  1. non-vreg operands equal bit for bit
2. vreg operands equal in tag, lval, btype, flags and imm (vreg word and type ignored)
3. a mapped arm temp matches only its partner, and a partner is taken by one temp
4. otherwise both roots equal and stable
5. if the operand is an lval, the memory it reads is unchanged between the two reads

**Checked by.**  1. line 167-168; 2. lines 169-174 (flags in the zeroed word and bytes 8+ are compared); 3. lines 175-180; 4. lines 181-182; 5. dd_middle_ok (no memory writes), dd_arm_op_ok (arms write only VAR slots) and dd_vars_ok (addrtaken VARs refused) in the same file

**Tried.**  p1.c: store *q between the diamonds with arms that load *p; was not merged (the store is refused by dd_middle_ok because the dest is a PARAM lval). p3.c: address-taken VAR written in arms and between; not merged, same output on all levels.

**Open.**  Volatile loads: the operand has no volatile test here and DD_HZ_READS allows MEM_READ, so a volatile load in both arms may be merged; I could not make the count of reads observable, so it is not shown. Condition 5 lives in other functions.

## `dd_slot_count`

- hash: 75f84e5ac0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of operand slots (dest excluded) to compare: 4 for ops with a slot 3, else 3.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  none (trivial)

**Open.**  nothing

## `dd_slot`

- hash: 659329fd67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand in src slot s of q (1,2,3), IROP_NONE when the op lacks it.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  none (trivial)

**Open.**  nothing

## `dd_var_slot`

- hash: 4c40ab5fb9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for an operand that is a whole, direct, lval access to the VAR's own stack slot.

**Needs.**  1. vreg is a VAR inside variables_live_intervals_size
2. tag STACKOFF, local, lval, not llocal
3. offset equals original_offset

**Checked by.**  1. lines 205-208; 2. lines 208-209; 3. line 209

**Tried.**  p3.c ran lines 205-206 only; p1.c ran up to 206 for non-VAR. Partial writes are caught later by btype compare and is_struct in dd_vars_ok.

**Open.**  Not looked at: a VAR whose slot offset moved after the interval was recorded (original_offset stale).

## `dd_var_ok`

- hash: ef9f75927f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the VAR is not addrtaken, volatile, complex or a struct.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  out/p4.c (verifier: VAR writes between two same-test diamonds, one address-taken VAR, one int, one long long): same, 3 of 3 lines ran.

**Open.**  nothing

## `dd_is_var_store`

- hash: b65be09289
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a STORE whose dest is a whole direct VAR slot.

**Needs.**  none beyond the types

**Checked by.**  not applicable (trivial)

**Tried.**  none (trivial)

**Open.**  nothing

## `dd_arm_op_ok`

- hash: 923eebed42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when q may sit in a matched arm: has a dest, no side-table annotation, and no hazard beyond reads and a whole-VAR value store.

**Needs.**  1. no annotation, has dest
2. no write, call, jump or other side effect except a VAR store
3. a VAR store is only an exact slot store

**Checked by.**  1. line 229; 2. line 232 with ir_q_hazards over IR_HZ_ALL minus allowed; 3. line 231 via dd_is_var_store

**Tried.**  p3.c reached it (4 of 5 lines); an arm with a call or an array store was not tried.

**Open.**  Which flags IR_HZ_ALL contains (volatile, ordering) was not read here. dd_var_ok is not applied at this point; dd_vars_ok does it later.
