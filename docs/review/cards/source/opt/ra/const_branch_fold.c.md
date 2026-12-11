# source/opt/ra/const_branch_fold.c

## `ra_fold_const_branches`

- hash: 7427037dae
- status: draft
- report: sccp-64bit-op-sign-extends-word-operand.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Turns a JUMPIF whose CMP has two block-locally constant operands into a JUMP (and NOPs the fall-through
up to the next jump target) or a NOP, NOPs the CMP, and returns the number of folds.

**Needs.**
1. The CMP found is the one that sets the flags the JUMPIF reads (no other flag writer between).
2. No other path enters between the CMP and the JUMPIF (the JUMPIF itself included) with different flags.
3. The CMP has no other flag reader: none between it and the JUMPIF, none after the JUMPIF or at its target.
4. Each constant's def dominates the CMP, listed jump entries included.
5. The same for hidden entries: `&&label`/IJUMP, asm goto.
6. Nothing between the def and the CMP changes the vreg: asm output, store through its address, call,
   post-increment base update.
7. The constants are compared at the CMP's width and signedness.
8. The NOPed fall-through has no other entry.

**Checked by.**
1. 165, 167 (TEST_ZERO, FCMP, calls only); any other flag writer: NOTHING.
2. NOTHING (the walk at 159-175 never reads is_target).
3. 169 for readers before the JUMPIF; after it or at the target: NOTHING.
4. const_branch_fold.c lines 58, 65, 69-72, 77, 82, 86, 91.
5. NOTHING (the map at 123-139 has JUMP, JUMPIF and switch tables only).
6. Line 53 rejects lvalue operands, line 95 rejects non-ASSIGN defs; post-increment base and ops without a dest
   (lines 75, 81): NOTHING.
7. 187-191, width taken from src1 only; cond tokens 41/195.
8. 109 for listed targets; hidden entries: NOTHING.

**Tried.**  None of these broke the function. Weak: it hardly folded.
- 1-3: loop shapes (loops.c, many.c, rot2.c, fold1.c): no difference.
- 5, 8: computed goto and asm goto (goto1.c, cg.c, agoto.c): no fold ran.
- 6: asm outputs (asm1.c) and address-taken locals (esc2.c): constant not resolved; esc.c missed.
- 7: wide, narrow and unsigned bounds (wide.c, rot.c): wide.c no fold; rot.c hit, but in ssa:sccp.
- setjmp and switch (brk.c, cg.c): no fold.
- tests/ir_tests/526 (f526.c): the always-taken path ran (44 of 46 lines), same.

**Open.**  The never-taken path (207-208) never ran. No program of mine reached a fold; only the existing test 526
did. A scan of ir_tests and gcc torture dumps suggests folds come mostly from imm,imm CMPs left by late loop
passes (`CMP #8,#64`). Test 395 shows flags crossing a JUMP to a SETIF at a join, so conditions 2 and 3 are not
only theoretical, but no JUMPIF case was built.

## `ra_eval_cmp_cond`

- hash: 06a4cbf1b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Evaluates a CMP condition token on two 64-bit values; -1 for an unknown token.

**Needs.**
1. Each token maps to the right relation (0x94 EQ, 0x95 NE, 0x9c LT, 0x9d GE, 0x9e LE, 0x9f GT, 0x92 ULT, 0x93 UGE, 0x96 ULE, 0x97 UGT).
2. The values are already normalised to the compare width (caller).
3. An unknown token returns -1, which the caller treats as "do not fold".

**Checked by.**
1. Lines 31-40: each case reads right against the usual tcc token numbering.
2. const_branch_fold.c: ra_fold_const_branches lines 187-191 sign-extend 32-bit values from the low word. That keeps the unsigned order, because every negative value sorts above every non-negative one.
3. Line 41 and caller line 195.

**Tried.**  No NOTHING. a1-a4, b1, c1, c2, d1, e1, f1, r1, r2 did not run it (constant loop guards are folded by SSA, arrive as a copy chain rejected at line 95, or the CMP is a jump target, line 58; -O0 VAR operands are rejected at line 53). Rework 2026-12-10 (third pass): a `switch` on a constant at -O0 does it. The front end lowers the dispatch to `T <- #c [ASSIGN]` (a TEMP) followed by `CMP T,#case; JUMPIF`, and nothing folds it before the pass (-dump-ir-passes: `T2 <- #3; CMP T2,#1; JMP if "=="` after ra_resolve_phis). out/rw3a.c (==-dispatch of int, unsigned, negative, 64-bit and case-range switches on constants) and out/rw3b.c (unsigned and signed case ranges, binary-search `>`/`>=` compares, fall-through cases, a `(unsigned char)` wrapped constant): same, 4 and 7 of 13 lines ran (the judge's count; the dumps show the `==`, `>S` and `>=S` tokens folded), correct output at every level. Never-taken folds NOP the CMP and the JUMPIF, and a later CMP of the same TEMP then resolves through the NOPs.

**Open.**  The `<`, `<=`, `!=` tokens are not produced by the switch dispatch, so lines 32-34/38 are checked by reading only. 8/16-bit compares: the front end converts the switch value and case labels to the promoted type before the dispatch, so the ASSIGN immediate is already normalised; no other source of an unnormalised immediate was found.

## `ra_try_resolve_const_local`

- hash: 72c58bedde
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the constant value if the operand is an immediate, or a non-lval vreg whose nearest earlier def in the straight-line run before cmp_idx is `ASSIGN #imm`; otherwise 0.

**Needs.**
1. A vreg operand is not an lval and the vreg number is valid.
2. No other path enters between the def and cmp_idx, including cmp_idx itself.
3. No instruction between the def and cmp_idx redefines the vreg.
4. The def is an ASSIGN of a non-lval immediate.
5. The walk does not cross a branch, return or computed jump.
6. Hidden entries (address-taken label, asm goto, setjmp) into the span are excluded.

**Checked by.**
1. Lines 53-55.
2. Lines 58, 65, 77, 82, 86, 91: is_target is tested at every position in the span, NOPs included. The def's own position is not tested, which is correct. The target map is built by ra_build_jump_target_map.
3. Lines 89-93 and 95. The walk stops at the nearest def of vr, and any non-ASSIGN def returns 0.
4. Lines 95-96.
5. Lines 69-72.
6. NOTHING in this function. A label whose address is taken is not in the map.

**Tried.**
- Item 3 only looks at the first dest (`tcc_ir_op_dest_vreg`) of an op. STORE_POSTINC is skipped as "defines memory", though it also updates its pointer vreg. I could not build a program in which that vreg is a constant compared right afterwards.
- Item 6: a1, a3 and a4 put an address-taken label with a second IJUMP entry between `x = 5` and `if (x == 5)`. Nothing folded (judge: same; in a3 and a4 3 of 36 lines ran, only lines 49 and 53; in a1 this function did not run at all). With label addresses taken, tcc keeps locals as lvals, so line 53 rejects the operand. d1 (always-inlined constant condition) is folded by the front end before the pass. The hole stays latent unless a non-lval vreg ASSIGN-immediate ever sits in front of an address-taken label.
- Items 1 and 5 in loop guards: b1, c1, c2 and e1 reached lines 95-96 only for non-ASSIGN defs.

**Open.**
- STORE_POSTINC and LOAD_POSTINC as secondary redefiners of the compared vreg.
- asm goto and setjmp entries into the span.
- Whether any pipeline state produces a CMP operand vreg that is an ASSIGN immediate right in front of an address-taken label.

## `ra_nop_dead_block`

- hash: 821cf14861
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Turns every non-NOP instruction from start_idx up to (not including) the next jump-target position into NOP, and returns how many it changed.

**Needs.**
1. Every instruction in the range is unreachable after the always-taken JUMP just before it. That means no entry other than the fall-through: no jump or switch target, no address-taken label, no asm goto target.
2. The range stops at the end of the code.
3. is_target is non-NULL and covers [0, n).

**Checked by.**
1. Line 109 handles jump and switch-table targets. Hidden entries (computed-goto labels, asm goto) are NOT checked here.
2. Line 108.
3. The caller: ra_fold_const_branches line 149 builds it for n.

**Tried.**
- Before the third pass: no program ran it (a1-a4, b1, c1, c2, d1, e1, f1, r1, r2), because ra_eval_cmp_cond never folded a branch as always taken.
- Rework 2026-12-10 (third pass): out/rw3a.c and out/rw3b.c (switch on a constant at -O0, see ra_eval_cmp_cond): same, 10 of 10 lines ran, correct output at every level. The always-taken case CMP becomes a JUMP and the rest of the dispatch (later CMP/JUMPIF pairs and the final `JMP default`) is NOPed up to the post-switch label.
- Hidden entry (item 1), probed with unjudged -O0 dumps (an `&&L` label right after a switch(3) whose cases all return or `goto *p`): the switch body always ends in a `JMP` to the post-switch label, so that label is in the target map and the NOPed range stops in front of it. The dispatch range itself is front-end code with no label inside, so no address-taken label can fall into it on this path.

**Open.**
- Hidden entries: an `&&label` or asm goto target inside the NOPed block, on a path other than the -O0 switch dispatch (none found).
- A NOPed range that contains the target of an earlier JUMP/JUMPIF from a position the map did not record, because t was outside [0, n).

## `ra_build_jump_target_map`

- hash: a4eefbd102
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a zeroed byte map of the code with 1 at every position that is the destination of a JUMP, JUMPIF or SWITCH_TABLE (entries and default); NULL if the code is empty.

**Needs.**
1. Every way to enter a position is marked: JUMP, JUMPIF, switch table entries and default, and also IJUMP-reachable labels, asm goto targets and setjmp re-entry.
2. Jump targets are read from the dest operand and are stored as indices into the same instruction array.
3. An out-of-range target is ignored.

**Checked by.**
1. Marked for JUMP, JUMPIF (lines 125-127) and SWITCH_TABLE (lines 128-138, run by e1). NOTHING for IJUMP-only labels, asm goto and setjmp; the callers' only defence is that the walks stop at IJUMP and SWITCH_TABLE (const_branch_fold.c lines 70 and 69-72) and that functions with taken label addresses keep locals as lvals.
2. Line 126 via tcc_ir_op_dest_imm.
3. Lines 127, 134, 137.

**Tried.**  Address-taken labels: a1, a3 and a4 did not fold, so no miscompile came out of the missing marks. Dense switch (e1): lines 129-137 ran and gave the right output.

**Open.**  Whether asm goto and setjmp functions can reach the fold with a non-lval ASSIGN-immediate vreg compare; not tried.
