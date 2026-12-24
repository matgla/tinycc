# source/opt/ssa/scalar/bool_norm.c

## `bn_fold`

- hash: 7bdd3ee550
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `CMP a,b; SETIF EQ/NE` on two {0,1} values (one of them possibly the constant) into `ASSIGN a`, `XOR a,#1` or `XOR a,b`, and NOPs the CMP.

**Needs.**
1. The SETIF is reached only through this CMP.
2. No instruction other than that SETIF reads the CMP's flags.
3. The condition is EQ or NE.
4. Neither instruction has a side-table annotation that changes what it reads.
5. No memory read moves into the new instruction.
6. a and b are 0 or 1 at the CMP, over their whole compared width.
7. The identity / complement choice matches the condition and the constant, also with the constant on the left.
8. The new op is correct when the operand width (8, 16, 64 bits) differs from the SETIF's int dest.
9. The operand block has the layout of the new opcode.
10. Use lists follow the moved reads.
11. a and b still hold the same values at the SETIF's position.

**Checked by.**
1. bool_norm.c:172 (is_jump_target of the SETIF).
2. bool_norm.c:182, only for the next non-NOP instruction. A reader further on: NOTHING.
3. bool_norm.c:234.
4. bool_norm.c:239.
5. bool_norm.c:245.
6. bool_norm.c:247 (k01_operand: 99-133 for temps, 59-97 for locals).
7. bool_norm.c:251-263, 273.
8. NOTHING (no width test; 282 gives the immediate a's btype and leaves the dest as it was).
9. bool_norm.c:303-304 (ASSIGN has SETIF's shape), 308 with 215-220 (new block for a binop).
10. bool_norm.c:295-296, 310-311.
11. bool_norm.c:170-175 (only NOPs between the CMP and the SETIF).

**Tried.**
- 2: one comparison reused as value, branch, select, switch and with a store in between (c.c f1 f2, d.c f7 f8, e.c f5 f6 f7): same. The IR was not dumped, so it is unknown whether any of them produced a second reader.
- 8: long long booleans as XOR, complement and copy, with nonzero high words in the source values (a.c, c.c f6 f7, e.c f8): same.
- 8: signed char, short, _Bool operands (b.c f1-f3, f.c f8): same.
- 6, extra: loops with swapped booleans, volatile local, setjmp/longjmp, bit-fields, union, computed goto, _Complex int (b.c f5 f7 f8, f.c f1-f7): same.
- 7: constant on the left through inlining and constant locals (e.c f1-f4; lines 257-262 ran): same.

**Open.**
- Lines 240 (annotated) and 254 (both constant) never ran.
- 2 rests on no earlier pass leaving two readers of one CMP separated by another instruction; not verified across passes.
- Seen while reading, not tested: gvn.c gvn_cmp_setif_rewrite NOPs a CMP without looking for further flag readers.

## `bn_not_test`

- hash: 22bc9f46c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** When a TEST_ZERO or CMP #0 reads a single-use `t = v ^ 1` with v in {0,1}, it tests v instead, swaps EQ/NE in the flag readers and returns 1.

**Needs.**
1. The test reads exactly its operands (no side-table annotation) and compares against 0.
2. t is a plain integer value, not a deref, symbol or 64-bit.
3. t has one definition, not a phi, and this test is its only use.
4. That definition is an unannotated `XOR v, #1`.
5. v is a plain integer value that is provably 0 or 1.
6. v holds the same value at the test as at the XOR.
7. Every reader of these flags tests only EQ or NE.
8. The inversion reaches exactly the readers that condition 7 examined.
9. No inverted reader can also receive flags from another compare (a join between the test and the reader, or a reader further down a jump target).
10. Use lists stay correct after the operand swap.

**Checked by.**
1. bool_norm.c:328, 330
2. bool_norm.c:335
3. bool_norm.c:338
4. bool_norm.c:341, 344
5. bool_norm.c:345 (k01_operand)
6. bool_norm.c:348 (TEMP only; single definition via k01_temp, bool_norm.c:102)
7. bool_norm.c:350 (fold.c: ssa_opt_flags_test_zero_only)
8. fold.c: ssa_opt_flags_invert_zero_test; its stop conditions match the checker's by reading
9. NOTHING for a fall-through join. For jumps, fold.c: fbt_target_flag_free looks only at the first real instruction of the target.
10. bool_norm.c:352, 354

**Tried.**
- 9: ternaries choosing between two boolean compares before a branch, `&&`/`||` on a shared boolean, a switch between the XOR and the test (b.c, e.g. f1, f3, f6; h.c f3-f5). No difference, but b.c never reached the rewrite, and no IR with two compares sharing a reader was produced.

**Open.**
- Rewrite seen in the IR only for TEST_ZERO followed by SELECT or a jump (c.c, f.c, h.c). The CMP #0 form and a SETIF reader were not confirmed to be rewritten.
- Lines 346, 349 and 351 (the refusals) never ran, so no program tested the guards on lines 345, 348 and 350 in the failing direction.
- a.c, b.c, d.c and e.c never reached the rewrite; their "same" says nothing about it.
- k01_operand / k01_var were read only as far as this function needs; they deserve their own card.

## `bn_annotated`

- hash: 4b5ab65452
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a side-table (barrel shift, 64-bit dead/zero half, BFI) changes what the instruction reads, so it proves no {0,1} range. Deciding (guard).
**Needs.**
1. Every side table that changes an instruction's operands is listed.
2. The tables are keyed by `orig_index`, which survives to this pass.
**Checked by.**
1. lines 48-49: four tables. A table added elsewhere would be missed (NOTHING enforces the list).
2. tccir_operand.c `*_at` getters: return 0 for orig_index < 0, so an instruction with no orig_index is treated as unannotated.
**Tried.**  p5.c (OR with shifted operand, CMP on shifted booleans, 64-bit combine): same at all levels. A negative orig_index could not be provoked from C.
**Open.**  Whether an instruction created by a pass (orig_index -1) can inherit a fused shift.

## `k01_var`

- hash: 580a0bb330
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether every write to local VAR vreg is a plain ASSIGN/STORE of a {0,1} value at least as wide as the read, with no address taken and no inline asm in the function. Deciding.
**Needs.**
1. The var is not reachable through a pointer (addrtaken and LEA).
2. All writers are found: every instruction that stores to the var has it as dest.
3. Each writer stores a provable {0,1} value, unannotated, whole-width (wb >= read_bytes, 1..4 bytes).
4. At least one writer; no read of an uninitialised var.
5. No inline asm / setjmp-style hidden write.
**Checked by.**
1. lines 63, 66.
2. line 77-80: only dest operands are scanned. NOTHING for ops that write a var without naming it in dest (LOAD_POSTINC/STORE_POSTINC pointer update, 2nd half of a pair dest); irrelevant for a {0,1} claim unless the var is a pointer, which needs UB.
3. lines 84-92.
4. line 96 (no writer: 0); uninitialised read is UB.
5. line 75 inline asm; setjmp not checked, but the facts are flow-insensitive so a longjmp re-entry does not change the writer set.
**Tried.**  p4.c (loop-set var, address-taken var, asm "+r" var, setjmp volatile): same. Parameters (P vregs) never reach here: k01_operand returns 0 for them (p1.c, same). Coverage of the success path of this function (line 96) was never reached by my programs, so the positive path is untested.
**Open.**  Positive path (all writers boolean) with a var read narrower than written; float-typed var (FLOAT32 counts as 4 bytes, imm 0/1 in a float var is raw bits); struct member vars.

## `k01_temp`

- hash: f7c3c29e07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether a single-def TEMP is provably {0,1}: a SETIF, an ASSIGN/LOAD of a {0,1} operand, `x & 1`, or AND/OR/XOR of two {0,1} operands. Deciding.
**Needs.**
1. Exactly one non-phi definition, inside the instruction array.
2. The defining op yields a {0,1} value at the width the temp is read.
3. Unannotated defining instruction (no fused shift / half / BFI).
4. LOAD src1 that is a value, not a deref: `LOAD T <- v` with v a {0,1} pointer-sized var would be UB.
**Checked by.**
1. lines 102-106 (def_count, def_instr). `def_phi_block` is NOT tested here (bn_not_test tests it; k01_temp does not): NOTHING if a phi can set def_count 1 with a def_instr.
2. lines 108-129.
3. line 110 (SETIF returns before it, fine: a SETIF has no tables).
4. NOTHING (LOAD of src1 via k01_operand; a VAR operand with is_lval is not rejected at line 154 either).
**Tried.**  p2.c (long long, signed char, unsigned long long booleans through ASSIGN/OR), p3.c, p5.c: same. No program made a pointer var that is only 0/1 and dereferenced without UB.
**Open.**  phi-defined temp with def_count 1; LOAD with lval VAR src1.

## `k01_operand`

- hash: b3df6bea0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether an operand is provably 0 or 1: a plain 0/1 immediate, a non-lval TEMP via k01_temp, or a VAR via k01_var (depth and var budget bounded). Deciding.
**Needs.**
1. Immediates are compared at full 64-bit value; symbols excluded.
2. A deref (is_lval) is never a range fact.
3. Param / other vreg types give no fact.
4. Recursion is bounded.
**Checked by.**
1. lines 140-143.
2. line 152 for TEMP. NOTHING for VAR: line 154-160 does not look at `op.is_lval`; the read width comes from the operand btype (the pointee type for a deref).
3. line 161 (P vregs give 0, p1.c confirmed).
4. line 138, `vars_left`.
**Tried.**  p1.c (param written with booleans: rejected, same), p2/p4/p5 same. A VAR-lval operand needs a pointer var holding only 0 or 1: UB, not tried further.
**Open.**  Same as k01_temp item 4.

## `bn_setif_consumer`

- hash: 4579c04013
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the SETIF right after the CMP (NOPs skipped) when it is the only flag reader the rewrite would starve, else -1. Deciding.
**Needs.**
1. The SETIF is the next live instruction after the CMP.
2. No other path enters at the SETIF (flags from another CMP).
3. No later reader of the same flags.
**Checked by.**
1. lines 170-174.
2. line 172, `is_jump_target` of the SETIF only. NOTHING for a label that sits on a skipped NOP between the CMP and the SETIF.
3. lines 179-183: only the next live instruction after the SETIF is examined. NOTHING for a JUMPIF/SELECT separated from the SETIF by a flag-preserving instruction.
**Tried.**  p3.c (a second compare of the same pair after a store of the first): same; the compiler emitted a separate CMP. A shared-flags second reader could not be built from C.
**Open.**  Items 2 and 3 with a pass that reuses flags (cmp CSE) before bool_norm; a jump target on a NOP.

## `bn_drop_use`

- hash: c8a72eb972
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes one instruction use of the operand's TEMP vreg from the use list; no-op for non-TEMP.
**Needs.**  none beyond the types.
**Checked by.**  trivial.
**Tried.**  ran in p2/p3.
**Open.**  nothing

## `bn_add_use`

- hash: 3f22ba4bbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds one instruction use of the operand's TEMP vreg to the use list; no-op for non-TEMP.
**Needs.**  none beyond the types.
**Checked by.**  trivial.
**Tried.**  ran in p2/p3.
**Open.**  nothing

## `bn_is_imm`

- hash: 7033e7b358
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether the operand is a plain non-symbol immediate equal to `want` (64-bit compare).
**Needs.**  none beyond the types.
**Checked by.**  trivial.
**Tried.**  ran.
**Open.**  nothing

## `bn_become_binop`

- hash: 105951f7e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns instruction idx into a 3-operand op by appending a fresh dest/src1/src2 block at the pool tail and repointing operand_base. Deciding (rewrite).
**Needs.**
1. The old SETIF block is left intact (other readers, e.g. side tables, do not index it by the old base).
2. The pool append may realloc: no pointer into the pool is held across the call.
3. The new instruction keeps its orig_index/side-table annotations meaning (none are set, since bn_annotated rejected both).
**Checked by.**
1. only idx's operand_base changes.
2. caller bn_fold re-fetches nothing after the call except `ns1/ns2` copies (values, not pointers): ok; the pointer `q` is taken after the adds (line 218).
3. bn_fold line 239 (annotated SETIF/CMP rejected).
**Tried.**  p2.c exercised the XOR path (8 of 8 lines), same.
**Open.**  Pool growth per fold (a function with many folds grows the pool; no limit besides K01_MAX_INSTRS).

## `bn_not_int`

- hash: ec66f39a16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True unless the operand is an INT8/16/32 non-64-bit value (so "no" answers are safe: callers bail).
**Needs.**  none beyond the types.
**Checked by.**  trivial.
**Tried.**  ran in p4/p5.
**Open.**  nothing

## `ssa_opt_bool_norm`

- hash: 393e5585be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass driver: for each CMP try bn_fold (CMP+SETIF on {0,1} values -> ASSIGN/XOR), then for each CMP/TEST_ZERO try bn_not_test; returns the change count. Deciding (as a group with bn_fold/bn_not_test).
**Needs.**
1. Instruction indices stay valid while the loop runs (rewrites only NOP/retarget in place).
2. bn_fold's own rewrite does not create a CMP-after-CMP flags dependency for bn_not_test.
3. Size cap: function with n > 8000 skipped (sound).
**Checked by.**
1. bn_fold writes only instructions i and j; the `n` is not changed.
2. bn_not_test calls ssa_opt_flags_test_zero_only (fold.c) before inverting; I did not re-read it.
3. line 363.
**Tried.**  p1-p5 (CMP of boolean pairs in 64-bit/char/int, params, address-taken vars, loops, setjmp): all same, no hit. Group: bn_fold's `x == y` (two non-constants) is deliberately not rewritten (line 292), so the predicate and rewrite agree.
**Open.**  bn_fold itself is not in this group: `b_const` XOR imm btype taken from `a` (INT64 for a 64-bit a with an INT32 dest) worked in p2.c at -O1/-O2 but I did not inspect the generated code; the VAR-with-lval and phi-def_count gaps above.
