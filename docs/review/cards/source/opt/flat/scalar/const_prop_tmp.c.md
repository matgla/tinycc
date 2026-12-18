# source/opt/flat/scalar/const_prop_tmp.c

## `cpt_propagate_src1`

- hash: 89e04d996e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces the src1 of instruction `i` with an immediate (same btype and signedness) when it is a TEMP or VAR whose constant is recorded in the current region, and returns 1.

**Needs.**
1. The record is the value src1 holds here: same region, no write since, including writes through pointers, calls, asm and ops that update their source.
2. src1 is read as a value, not as an address to load through (TEMP lvalue, VAR llocal or other VAR dereference).
3. src1 is not the address of a variable.
4. The op accepts an immediate in src1 (it is not required to be a register, and does not write back to src1).
5. The constant has the same value at src1's width and signedness.
6. A CMP with an immediate first operand and a register second operand does not change what any flag reader sees.
7. The rewrite keeps the access width of a narrow STORE_INDEXED / STORE_POSTINC value.

**Checked by.**
1. const_prop_tmp.c:122,132 (generation); const_prop_tmp.c: tcc_ir_opt_const_prop_tmp_core, cpt_mark_addrtaken (LEA and volatile only), cpt_track_tmp_def, cpt_track_var_def. For ops that update their source (IR_HZ_UPDATES_SRC is excluded from the boundary mask): NOTHING.
2. const_prop_tmp.c:249 (235-237). For a VAR that is lval but not llocal and holds a pointer in a register: NOTHING.
3. const_prop_tmp.c:247.
4. const_prop_tmp.c:244 (SWITCH_TABLE, IJUMP). For LOAD_POSTINC / STORE_POSTINC base: NOTHING.
5. const_prop_tmp.c:267,269. INT64 and float btypes are passed unchanged (105).
6. const_prop_tmp.c:255-264, only partly: it asks that src2 has a recorded constant, not that cpt_propagate_src2 will substitute it (barrel shift, width test). The remaining case relies on codegen handling `CMP #imm, reg` (not verified in codegen).
7. tccir_operand.c: tcc_ir_set_src1.

**Tried.**
1 (source update): b2.c `*p++ = k` in straight code: same. No program made a post-increment base a tracked constant.
1 (address taken): a1.c escaping `&x` via global, struct field, ?: and inline callee: same.
2: a3.c, c1.c constant pointer dereferences in a branch not taken; dumps of c1.c at -O1/-O2 showed constants reaching TEMP only and no `V***DEREF***`.
4: no program; whether post-increment ops exist when this pass runs was not checked.
5: a2.c, b3.c, d2.c narrow, mixed-sign and 64-bit constants: same.
6: b1.c, a3.c, d2.c signed, unsigned, 64-bit and shifted-operand compares: same; the shifted-src2 form was not confirmed in a dump.

**Open.**  Weak on conditions 4 and 6: neither a constant post-increment base nor a CMP left with immediate src1 and register src2 was confirmed to occur. Dereference faults in condition 2 would only show in code that runs, which a portable program cannot do with a constant address, so "same" there says little. cpt_track_* and the caller were read but not reviewed on their own.

## `cpt_propagate_src2`

- hash: de69798ccf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Replaces a TEMP or VAR src2 whose constant is tracked in the current region with an immediate of the operand's width, returning 1 if it rewrote.

**Needs.**
1. The op has a src2, and it is a value read, not a load through the vreg.
2. src2 is not the address of the VAR (`&x` as an operand).
3. src2 carries no barrel shift.
4. The tracked constant is still the vreg's value here (same region, no redefinition, no hidden write).
5. The immediate has the value the operand would have read at its 8/16/32-bit width and signedness.
6. The operand reads the vreg from offset 0 (not a part such as an imaginary half).
7. A narrow src2 of a 64-bit AND/OR/XOR is extended by its own signedness.
8. The consumer of src2 treats an immediate like the register (index scale, shift count).
9. No operand flag other than is_unsigned changes the meaning of src2.

**Checked by.**
1. 280, 289.
2. NOTHING here (cpt_propagate_src1 has the test, this function does not); relies on cpt_mark_addrtaken, which sees only LEA.
3. 286.
4. 292 (const_prop_tmp.c: cpt_operand_const, cpt_track_tmp_def, cpt_track_var_def, core loop). Ops that update a source (LOAD/STORE_POSTINC): NOTHING (cpt_is_block_boundary excludes IR_HZ_UPDATES_SRC).
5. 296, 298. INT64 and other btypes pass unchecked.
6. NOTHING.
7. NOTHING: 303 zero-extends without looking at src2.is_unsigned.
8. NOTHING.
9. NOTHING: 306-307 rebuild the operand and keep only is_unsigned.

**Tried.** No hit; "same" means attacked, not guarded.
- 2: &x in compares and arithmetic, direct and through inline helpers (a.c, k.c): no substitution happened, and the k.c dumps at -O1/-O2 have no `Addr[` operand.
- 4: loop counters, asm "+r", assignment inside ?:, address passed to a call (f.c): same. Post-increment of a constant pointer: not run.
- 6: _Complex int imaginary part, union bytes and halves (e.c): same; not confirmed that a part read of a VAR was ever formed.
- 7: signed char/short/int/bitfield constants into 64-bit AND/OR/XOR (b.c, d.c, i.c): same; 301-304 ran in b.c and d.c, but not confirmed that a signed narrow operand reached them.
- 8: constant array index, 64-bit shift counts, soft-double operands (c.c, e.c, i.c): same.
- 9: complex and float constants (e.c): same.

**Open.**
- Line 287 (barrel-shift bail) ran only in c.c (judge re-run 2026-12-07; which operand took it was not checked).
- Whether any pass makes an `&x` VAR operand or a signed narrow src2 under a 64-bit op is not established; the front end appears to emit LEA and explicit extension.
- Post-increment ops and a constant (MMIO-style) pointer cannot be run on the hosts and were not examined in IR.

## `cpt_try_fold_identity`

- hash: 8fb3ea60b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites a 32-bit OR/XOR/ADD/SUB/SHL/SHR/SAR with an identity immediate 0 into an ASSIGN of the other (register) operand and returns 1; otherwise returns 0.

**Needs.**
1. 0 is an identity at that position: right side for all seven ops, left side only for OR/XOR/ADD.
2. The zero is a plain constant whose whole value is 0, not a symbol address.
3. The zero operand is not a memory read (is_lval on an immediate), since the rewrite drops it.
4. The instruction has no barrel-shifted operand.
5. The kept operand is a register value: no load, address, symbol or constant.
6. The destination is not a store through a pointer.
7. Kept and destination are 32 bits wide, so the copy hides no extension or truncation.
8. A complex integer (btype INT32 with is_complex) keeps both halves: kept and destination agree on complexity.
9. Nothing consumes flags or another side effect of the arithmetic instruction.
10. ASSIGN's operand layout matches: dest and src1 stay in place, src2 is dropped.

**Checked by.**
1. 369-373
2. 369, 371
3. NOTHING
4. 363
5. 378-379
6. 379
7. 379-380
8. NOTHING
9. 360-361 (carry chains use the separate ADC_GEN/ADC_USE ops); other flag consumers: not traced
10. 382-384 (tccir_operand.c: tcc_ir_set_src1; src2 is not read for ASSIGN)

**Tried.**
- 3: nothing run. A C program that reaches it must dereference address 0, which the judge's hosts cannot execute.
- 8: a.c, `_Complex int` plus and minus an int variable holding 0, both orders, and real-to-complex results: same (attacked, not guarded).
- 8: e.c, `_Complex int` plus and minus a complex zero, loop accumulation, `+=`: same, but lines 370-373 and 378-385 did not run, so it proves nothing about the rewrite.
- 7: b.c, low and high words of 64-bit values, float bits through a union, narrow casts: same.
- 5, 6: d.c, bitfields, volatile reads, address-taken local, post-increment: same.
- 1: c.c and g.c, unrolled accumulators with zero starts and zero shift counts: same.
- 4: g.c, shifted operands in accumulators (line 364 ran): same.

**Open.**  Whether a complex ADD/SUB with a literal zero reaches this function with is_complex set was not confirmed in the IR (a.c ran the rewrite lines, but it was not checked which operands were complex). Condition 3 matters only for a (volatile) read of address 0, which is undefined in C although the address is readable on Cortex-M. No IR dumps were inspected.

## `cpt_try_softfp_cmp_fold`

- hash: bac425604a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For a void call to `__aeabi_c{f,d}cmp{le,eq}` with two immediate arguments, it NOPs the call and its params and turns the single following JUMPIF into JUMP/NOP, or the SETIF into `ASSIGN 0/1`.

**Needs.**
1. The callee is the runtime helper, not a function of this unit with that name.
2. Both operands found belong to this call (params 0 and 1).
3. Each immediate holds the full raw bits of a float/double of the callee's width (not a truncated or converted integer).
4. The host compare equals the target helper's (signed zero, denormals, infinities).
5. The result for each condition token equals the flags the target helper leaves, including unsigned tokens and NaN.
6. The rewritten instruction is the only reader of the call's flags.
7. No other path enters the reader (label, computed goto, asm goto, switch).
8. The recorded SETIF constant is valid only where this ASSIGN is the reaching def.
9. After a JUMPIF is rewritten, data tied to the removed CFG edge (SSA phi operands) is dropped, also when the source block stays reachable.

**Checked by.**
1. 439 (`ir_opt_helper_table_name`)
2. 445 (match by call id)
3. NOTHING (447 tests only that it is immediate)
4. NOTHING (452 uses host float/double arithmetic)
5. 455-456 for NaN GT/GE/UGT/UGE; otherwise NOTHING (relies on the helper setting flags like `cmp r,#0`; `ir/gen/float.c` comment says so, runtime source not read)
6. 430-432 (`ir_opt_flag_consumer`; only adjacent second readers), 434 rejects SELECT
7. 430 (`is_jump_target` in `ir_opt_flag_consumer`)
8. 478-485 (TEMP only, new generation); `const_prop_tmp.c: tcc_ir_opt_const_prop_tmp_core` bumps at block starts
9. NOTHING (`cprop.c: ssa_opt_const_prop_tmp` prunes only operands of unreachable preds)

**Tried.**  All "same": attacked, not guarded.
- 3: union-punned doubles with all-ones and low-word-only bits, negative NaN float, constant denormals (a.c, b.c).
- 4: 0.0 vs -0.0, smallest denormals, NaN (a.c, b.c).
- 5: all six relations and negated branches, float and double, constant NaN (a.c, b.c).
- 9: goto into a join past a constant compare, in if/switch/loop, with a struct member, helper return or pointer load as the constant (c.c, e.c, f.c, g.c); c.c, e.c, g.c again with TCC_DISABLE_PASS=const_prop_tmp.
- hidden entry / returns-twice: computed goto, asm goto, setjmp loop around constant compares (d.c).

**Open.**
- Condition 9 is weak: I did not confirm in a dump that any program left a stale phi operand after ssa:const_prop_tmp. f.c did not reach the rewrite at all.
- The batch3 dump showed inline FCMP (a DCP-style target), not the judge's helper calls, so the IR the judge compiles was not inspected.
- Lines 438, 443, 446 never ran in any program (refusal paths); 432 and 435 ran only in d.c (judge re-run 2026-12-07).
- `cfcmpeq`/`cdcmpeq` callees are not emitted by the FP lowering read here; not exercised on purpose.

## `tci_value`

- hash: 88b70c5613
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reassembles the int64 constant from the lo/hi halves.

**Needs.**  1. hi is read as uint32 so no sign smear into lo.

**Checked by.**  1. line 32 (hi masked via uint32 cast).

**Tried.**  none

**Open.**  nothing

## `tci_set`

- hash: 6367188633
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores gen and splits an int64 into lo (uint32) and hi (int32).

**Needs.**  1. exact inverse of tci_value.

**Checked by.**  1. lines 38-39 (round trips for all 64-bit values).

**Tried.**  none

**Open.**  nothing

## `ir_opt_fit_const_to_operand`

- hash: fb8f040990
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Truncates/extends val to the operand's btype width and signedness; wider types unchanged.

**Needs.**  1. is_unsigned describes the access, not an inherited width.

**Checked by.**  1. NOTHING in the function; callers use cpt_const_survives_operand (line 92/103) first.

**Tried.**  Narrow cases in a2.c g1/g2/g9, a1.c; all agreed.

**Open.**  nothing

## `cpt_const_survives_operand`

- hash: e900cec572
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether fitting val to op's width/signedness leaves its value unchanged (values needing >32 bits at INT32 pass).

**Needs.**  1. INT8/16: fit equals val.
2. INT32: re-reading the same 32 bits under the other signedness is refused.
3. INT64 and others: always survives.

**Checked by.**  1. line 92.
2. lines 100-103.
3. line 105 (nothing needed).

**Tried.**  none

**Open.**  nothing

## `cpt_make_const`

- hash: 707e328eb5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds an imm32 operand, or a pooled I64 operand when val does not fit int32, with the given btype.

**Needs.**  1. val==(int32_t)val picks imm32 so value survives.
2. btype matches how the value is read (is_unsigned set by caller).

**Checked by.**  1. line 110.
2. callers.

**Tried.**  none

**Open.**  nothing

## `cpt_operand_const`

- hash: 359ad9be53
- status: draft
- report: const-prop-tmp-ignores-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the tracked constant of a TEMP or VAR operand when its generation is current.

**Needs.**  1. gen equals current_gen, i.e. no intervening block boundary or redefinition.
2. the operand reads the vreg itself (not through it) -- left to callers (cpt_operand_reads_through).

**Checked by.**  1. lines 122, 132.
2. callers (cpt_operand_reads_through).

**Tried.**  none

**Open.**  Computed-goto labels: see open report const-prop-tmp-ignores-computed-goto-label.md.

## `cpt_scan_max_positions`

- hash: 846fbf0376
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the largest dest TEMP and VAR positions so the info tables are sized.

**Needs.**  1. every defining op counted.

**Checked by.**  1. lines 147-160.

**Tried.**  none

**Open.**  Sources that are used but never defined (params) are not counted; callers check pos <= max.

## `cpt_mark_addrtaken`

- hash: fb683e01e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks VARs whose address is taken by LEA, or that are volatile, as never tracked.

**Needs.**  1. every address escape of a VAR is a LEA of that VAR.
2. volatile VARs are excluded.

**Checked by.**  1. lines 171-178.
2. lines 183-185.

**Tried.**  none

**Open.**  Address escapes via other ops than LEA not checked.

## `cpt_is_block_boundary`

- hash: 98f5d36159
- status: draft
- report: const-prop-tmp-ignores-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops that end a region: control transfer, asm, VLA, setjmp landing and so on.

**Needs.**  1. every op that can change a tracked VAR or enter elsewhere is listed.

**Checked by.**  1. lines 193-195 via the hazard bits.

**Tried.**  none

**Open.**  Computed-goto landing labels: known open report.

## `cpt_try_switch_table_fold`

- hash: e9a34b842c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces a SWITCH_TABLE with a constant TEMP index by a JUMP to the matching target.

**Needs.**  1. index value is full width as the switch compares.
2. table id valid.
3. unsigned vs signed index range.

**Checked by.**  1. line 208 (tci_value).
2. line 210.
3. line 214 (signed int64 index; a2/s1 g4/g5 cases agreed).

**Tried.**  a2.c g3-g5 (positive, 0xffffffff, -1) agreed; s1.c (verifier: g3-g6, 20 of 23 lines of this function ran) same.

**Open.**  nothing

## `cpt_operand_reads_through`

- hash: 91bd41c4d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an operand reads through its vreg (lvalue TEMP or llocal VAR), so a constant for the vreg is not the operand's value.

**Needs.**  1. all deref forms listed.

**Checked by.**  1. lines 235-237.

**Tried.**  none

**Open.**  nothing

## `cpt_try_fold_binop`

- hash: 91383a4bf6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Folds a binop with two immediate sources into an ASSIGN of the result.

**Needs.**  1. no barrel shift annotation.
2. the 32/64-bit width of the operation is btype of src1.
3. UMULL/SMULL result is 64-bit.
4. shifts >= width are not folded.

**Checked by.**  1. line 323.
2. line 327-329 (src1 only; src2 and dest width NOT consulted).
3. lines 330-331.
4. const_binop 26-27; the SHL v2>=32 branch at 334 is unreachable for 32-bit.

**Tried.**  a1.c f1-f7, b1.c m1-m7: 64-bit ops with 32-bit operands all agreed (open report sccp-64bit... is the ssa analog).

**Open.**  Mixed-width operations when src1 is INT32 but dest is INT64 not producible.

## `cpt_try_cmp_setif_fold`

- hash: a6c4e45139
- status: draft
- report: cmp-fold-signed-cast-of-unsigned-const.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Folds an immediate CMP followed by a single SETIF into an ASSIGN of the result.

**Needs.**  1. the SETIF is the only flags reader.
2. the condition's signedness is the compare's own.
3. barrel shift handled.
4. width follows operand btype.

**Checked by.**  1. line 397.
2. NOTHING: the evaluator re-derives unsignedness from the operands' is_unsigned.
3. line 411.
4. cond_util.

**Tried.**  c2.c q3 and b1.c m8: hit.

**Open.**  See cmp-fold-signed-cast-of-unsigned-const.md.

## `cpt_track_tmp_def`

- hash: b32b6d5c92
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from Sonnet 5.5)
- kind: fact

**Says.**  Records or invalidates the constant of a TEMP defined at instruction i.

**Needs.**  1. redefinition drops the const.
2. store/funcparam dests are uses.
3. recorded value survives the dest width.
4. FTOF conversions convert bits.

**Checked by.**  1. `const_prop_tmp.c`: redefinition invalidation; 2. `!dest.is_lval` check (non-lval `STORE` to a `TEMP` dest defines it, `STORE` with `dest.is_lval` is excluded); 3. `cpt_const_survives_operand`; 4. `TCCIR_OP_CVT_FTOF` branch.

**Tried.**  a2.c g8 float/double agreed.

**Open.**  nothing

## `cpt_track_var_def`

- hash: 5fa9f720e5
- status: draft
- report: const-prop-tmp-ignores-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records or invalidates the constant of a VAR defined at instruction i.

**Needs.**  1. address-taken/volatile VARs not tracked.
2. only plain ASSIGN/STORE with sym-free immediate recorded.
3. width survives.
4. fact valid at every entry of the use.

**Checked by.**  1. line 554.
2. lines 556-559.
3. line 560.
4. NOTHING for computed-goto labels.

**Tried.**  a1.c (18 of 20 lines ran) same. a3.c is unclean (h6 overflows long long under the hosts), so its loops prove nothing.

**Open.**  Known: const-prop-tmp-ignores-computed-goto-label.md.

## `tcc_ir_opt_const_prop_tmp_core`

- hash: 4f51aea840
- status: draft
- report: cmp-fold-signed-cast-of-unsigned-const.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Walks the flat IR once, tracks TEMP and non-address-taken VAR constants per block (generation counter), substitutes them into src1/src2, folds all-immediate binops, 32-bit identities, constant CMP+SETIF, constant SWITCH_TABLE and constant soft-float compare calls.

**Needs.**
1. A recorded constant holds on every entry to the instruction that uses it (block starts, jump targets, computed-goto / hidden entries).
2. A tracked VAR is not modified behind the pass (address taken, volatile, asm, calls with escaped pointers).
3. A substituted constant has the operand's width and signedness (narrow, unsigned, 64-bit with 32-bit operands).
4. Folded binops (shifts >= 32, UMULL/SMULL, div/mod, 64-bit) give the machine result.
5. A CMP+SETIF fold evaluates with the signedness of the condition, not of the constant's flag.
6. The folded flag reader is the only reader of those flags.
7. A barrel-shifted src2 is never replaced or folded unshifted.
8. A SWITCH_TABLE fold picks the same target as the runtime compare (signed/unsigned index, range).
9. A soft-float compare fold matches runtime for NaN, -0.0, inf.
10. An operand that reads through its vreg (lvalue / llocal) is not replaced by the constant.
11. A redefinition of a TEMP/VAR (multi-def, loop) drops or replaces the fact.

**Checked by.**
1. 622 (block starts bump gen), 645-648 (boundary ops); computed-goto entry: NOTHING (open report const-prop-tmp-ignores-computed-goto-label.md)
2. 183-185 volatile, 171-179 LEA address-taken, 193-195 asm/VLA boundary; escape other than LEA: no other path found
3. 267, 296, 508, 560 cpt_const_survives_operand + 269/298/536/562 fit; 64-bit widening 300-305 (open report sccp-64bit... for the SCCP analogue)
4. ir_opt_const_binop (const_eval.c, not reviewed) + 334-342 shift fix-up
5. NOTHING (open report cmp-fold-signed-cast-of-unsigned-const.md; hit by out/a4.c c1)
6. 397 ir_opt_flag_consumer, 430
7. 286, 323, 363
8. 214-217; unsigned/negative index goes to default (a4.c s2, s3 same)
9. 455 nan_compare_branch_result; ordered cases pass (a2.c same)
10. 249, 289 cpt_operand_reads_through
11. 539, 565, 568 (invalidate), 532

**Tried.**
- out/a1.c UMULL/SMULL, 64-bit shifts/or/xor with 32-bit constant operands, div/mod: same.
- out/a2.c float/double compares with NaN, -0.0, inf folded: same.
- out/a3.c VAR constants across loops, switch fallthrough, goto, do-while, narrow char/short wraparound, aliased x via pointer: same.
- out/a4.c switch table folds (signed/unsigned/negative/narrow index) same; compare folds: c1 hit = known open report; c2-c4 same.
- out/b1.c identity folds (x|0, x+0, x>>0 narrow, 64-bit, short), div/mod/shift consts, float<->double CVT_FTOF: same.

**Open.**  Weak: the code ran (53-55 of 59 lines) but only ~7 programs. Not tried: LOAD/STORE_POSTINC updating a tracked pointer VAR (IR_HZ_UPDATES_SRC is excluded from boundaries), VARs escaping other than via LEA (nested functions, setjmp), ir_opt_const_binop internals, SSA entry (ssa:const_prop_tmp). Computed-goto path left to the open report.

## `tcc_ir_opt_const_prop_tmp`

- hash: 32fc1a41a1
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Pass entry wrapper that returns 0 if `"const_prop_tmp"` is disabled and otherwise runs `tcc_ir_opt_const_prop_tmp_core(ir)` under `TCC_PASS_TIMED`.

**Needs.**
1. None beyond the types (`ir` non-NULL when not disabled).

**Checked by.**
1. `tcc_ir_opt_const_prop_tmp:660-663` (trivial pass-gating and timing wrapper; callers in `pipeline_table.c` pass non-NULL `ir`; note `const-prop-tmp-ignores-computed-goto-label.md` is on `tcc_ir_opt_const_prop_tmp_core` / helpers).

**Tried.**
- Trivial (4/4 lines covered in all runs, e.g. `out/t01_vt_store.c`).

**Open.**
- Nothing.
