# source/ir/known_ext.c

## `ke_cse_extensions`

- hash: 52e74e7af1
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites a zero-extension (`X AND #m` / `X UBFX #0,#w`) of a single-def TEMP into a copy of an earlier identical extension (same TEMP, same mask) whose block dominates it.

**Needs.**
1. X has the same value at both extensions (X has exactly one definition, and it dominates both).
2. The earlier extension j executes before i on every path to i (dominates; in one block, j precedes i).
3. Same operation on the same bits: equal mask, source read whole, neither a barrel/shift64/zero-half special form.
4. dest_j is still intact at i: one definition, not rewritten in between.
5. dest_j can be read with i's type (retype to i's dest btype is a plain register copy).
6. The CFG and block map describe the current instruction array.
7. X is not written behind the pass's back (POSTINC, asm output, pinned/stack dest).

**Checked by.**
1. 724 (ndefs[pos]==1, definitions counted at 796-801 and phis 830); SSA single-def + def dominates uses.
2. 729-735 (instr_to_block, tcc_ir_cfg_dominates; j taken from earlier indices only, 718/731).
3. 723 via ke_ext_operand 483-514, 731-734 (masks[j]==mask).
4. 726-727 (dest ndefs==1).
5. 745-746 (retype), relying on the file's claim that a TEMP's image is a whole word.
6. 1004 (num_instrs == n, instr_to_block present).
7. NOTHING in the function: poison[] is not consulted (724). Not reachable at this point: POSTINC is created after RA (regalloc_post.c:1853); asm operands were V0 (VAR) in my test.

**Tried.**
- AND vs UBFX of one volatile-loaded word, joined/branch/loop shapes (a2, b1, e1): CSE fires, outputs agree at all levels.
- Mask wider than the dest type (uint8_t of w&0x1FF, int8_t, uint16_t of 20-bit mask) (c1): same.
- Narrow-typed stores of extensions into struct fields (f1) and narrow/signed source temps (g1): same.
- Register pressure forcing dest_j to spill (e1 p1), irreducible gotos (e1 p3), switch fallthrough (e1 p4), loops with conditional j (e1 p2): same.
- Inline asm "+r" modifying w between two extensions (d1): not reached, w is a VAR, the pass does not run on it.
- Line 728 (dest with two defs) and 746 (retype) never ran in any program: weak on those branches.

**Open.**  Line 728 and 746 never executed, so a dest typed differently from the previous one and the multi-def dest case are unattacked. Condition 7 has no line; only the late creation of POSTINC protects it.

## `tcc_ir_known_ext`

- hash: ef01008e4c
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Computes per TEMP a mask of possible set bits and a sign-extension width (optimistic fixpoint over instructions and phis), then turns a redundant zero/sign extension (AND/UBFX/SBFX/narrow register LOAD), a `X ? 1 : 0` of a 0/1 TEMP, and a second identical extension on a dominated path into a copy (or `X ^ 1`), narrows a word LOAD read only through an 0xFF/0xFFFF AND, and publishes the return class of a static function (r0 bits at every return).

**Needs.**
1. A TEMP's mask/width covers every definition: each def is a plain register dest (ke_plain_def) or a phi, anything else (pinned/stack dest, 64-bit/float use, post-inc/asm write) makes it unknown.
2. An undefined, partly undefined or non-TEMP phi incoming makes the phi unknown.
3. Every transfer function over-approximates what the code generator leaves in the register (narrow load signedness, STORE to narrow TEMP, imm/sym operands, shift counts, UDIV/UMOD, CLZ, SETIF/BOOL).
4. The sign-width transfer likewise (AND/OR/XOR/SELECT max, SAR minus k, SBFX, narrow signed loads).
5. The fixpoint converged (else no fact is used).
6. An extension is only dropped when the operand is a plain 32-bit VREG TEMP, not a shifted/BFI/64-bit-half special form, dest scalar32.
7. CSE of extensions: both values single-definition, the first dominates the second, same mask, source not rewritten between.
8. Bool select: TEST_ZERO/CMP #0 of X directly precedes, no jump target between, X mask within 1, only NE/EQ with 1/0 immediates.
9. Narrow load: the word load defines a single-def TEMP read exactly once (by the AND), load is not volatile and not through a register-based stack slot; little-endian.
10. Return class: callee is the direct, non-weak, internal-visibility function whose definition the call reaches; every exit of its body is a RETURNVALUE whose operand the masks describe; the class matches the Sym that the callee's body published (not shared with another function).
11. Self recursion: assumed mask only grows and is re-derived every sweep.

**Checked by.**
1. known_ext.c 786-811 (poison for 64-bit/non-scalar operand, post-inc/asm slots, non-plain dest), 960/938 poison tests at each rewrite; asm-touched variables stay VAR vregs so never TEMPs.
2. 832-840, 891-897 (non-TEMP incoming gives KE_ALL), 899 (poison or undefined).
3. ke_transfer 234-347 (default KE_ALL for every unmodelled op); narrow signed paths 269-274, 284-289.
4. ke_transfer_sw 351-443 (default 32), ke_sw clamps with ke_mask_sw (149-150).
5. 925-926.
6. ke_ext_operand 480-515, ke_reg_ext_operand 583-620 (barrel/shift64/zero_half/bfi checks).
7. ke_cse_extensions 724-736 (ndefs==1 for src and dest, tcc_ir_cfg_dominates; dominance argument holds for SSA single defs). The poison flag is not tested here, but nothing it covers (post-inc, asm) exists at this pipeline point.
8. ke_bool_select_operand 633-676 (is_jump_target on the select only; a NOP between the test and the select that is itself a jump target is not checked: 657-661).
9. ke_narrow_load 689-699 (ndefs/nuses/defidx, volatile, STACKOFF vreg); nuses counting 793-794 and 836.
10. ke_direct_callee 204-217, ke_ret_type_ok 520-534, ke_body_returns 542-578, function.c:1808-1811 (publication, min on recompile).
11. 913-923.

**Tried.**
- Return classes: static narrow/bool/small-struct/struct-with-float returns, recursion, mutual tail positions, class from 0/1, 0xFF, 0xFFFF returns (a1, b2, b3, h1): same.
- Class stored in the function type Sym shared between two functions (typeof(g) h; typedef F g, h): not shared, same (e1, e2, t1, t2).
- Sign-width and mask chains through SAR/SHL/SHR/UMOD/UDIV/CLZ/AND/phis, narrow loops and switches (a2, c1, d2, f2, b4): same.
- Narrow word load rewrite with two readers, store in between, loops, union and volatile (a3, c2): same.
- CSE of identical extensions across branches, loops, with a redefinition between (c3): same.
- Bool select/SETIF 0/1 rewrite on joins, loops, flipped forms (a4, d1): same.
- 64-bit mixing with halves of long long (f1): same.
- Inline asm "+r" altering a TEMP between two identical extensions (b1): asm variables are VARs, never reach the pass: same.

**Open.**
- Condition 8 (a NOP that is a jump target between TEST_ZERO and SELECT, flags then from another path): no C source found that builds it.
- Condition 7: poison is not consulted, relies on postinc/asm TEMP writes not existing before RA; not provable from C.
- Phi copies typed narrow at phi resolution (condition 3 for phi dests): could not build a phi of narrow signed type whose operand has bits beyond the type.
- ICF interplay (identical bodies, class publication) and recompilation under a promise (ret.c gfunc_return_keep_zext_promise) were read, not attacked.
- Weak: several rewrite lines (select rewrite, sext rewrite) ran rarely in the judge's coverage even where the IR dump shows them changing, so many "same" are shallow.

## `ke_temp_pos`

- hash: 7cda1270f8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the position of a TEMP vreg operand in the KnownExt table, or -1 if the operand is not a valid TEMP.

**Needs.**
1. The vreg encoding format (TCCIR_DECODE_VREG_TYPE, TCCIR_DECODE_VREG_POSITION) correctly decodes the operand's vreg field.
2. `ke->nt` equals the actual number of modeled temps in the function.

**Checked by.**
1. NOTHING.
2. `source/ir/known_ext.c: ke_analyze` (sets ke->nt from the function's temp count during setup).

**Tried.** Reached by r1_1.c, r1_2.c, r1_3.c, r2_1.c, r2_2.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c; all verdicts "same", no break found.

**Open.** The vreg encoding format is assumed correct by the IR infrastructure; no program independently verified that a mis-encoded vreg would be caught.

## `ke_is_scalar32`

- hash: 212b44b726
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns whether an operand is a non-complex scalar of type INT32, INT8, or INT16.

**Needs.**
1. The operand's `is_complex` flag and `btype` field are correctly set by the IR producer.

**Checked by.**
1. `source/ir/tccir_operand.c: irop_get_btype` (reads the btype field directly); the is_complex flag is set by the front end during lowering.

**Tried.** Reached by all programs that ran the pass (r1_1 through r2_6, all "same"); no break found.

**Open.** Nothing.

## `ke_val`

- hash: a96ebe34a8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the set of bits a value operand may have set when an instruction reads it, or KE_ALL if unknown.

**Needs.**
1. `ke->bits[pos]`, `ke->defined[pos]`, and `ke->poison[pos]` are consistent with the IR state (i.e., the fixpoint has converged and no hidden incoming value is omitted).
2. The operand's tag, type, and flag fields are correctly set.

**Checked by.**
1. NOTHING (the fixpoint convergence is the caller's responsibility; hidden-entry omissions are not modeled).
2. `source/ir/tccir_operand.c: irop_get_tag`, `irop_is_64bit`, `irop_is_sym` (read fields directly).

**Tried.** Reached by r1_1.c, r1_2.c, r1_3.c, r2_2.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c; all verdicts "same", no break found. The hidden-incoming condition (Need 1) was not exercised: no program produced a phi with a hidden CFG edge supplying a wide value to a modeled TEMP.

**Open.** The hidden-entry condition (a computed-goto or asm-goto edge supplying an unmodeled value to a phi) was not tested by any program. The reviewer's analysis identifies this as an open path but no valid program produced the required IR shape.

## `ke_width_mask`

- hash: 2fad60e382
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 0xFF for INT8, 0xFFFF for INT16, and KE_ALL for any other btype.

**Needs.** None (trivial lookup; correct for all valid btype values).

**Checked by.** None needed.

**Tried.** No program reached this function (listed as "did not run" in every verdict).

**Open.** No program exercised this function. The caller `ke_load_mask` (L163) was reached by some programs but the narrow-type branch was not taken.

## `ke_imm_sw`

- hash: 3d21608754
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the narrowest width w (1..32) such that sign-extending the low w bits of v reproduces v exactly.

**Needs.** None (pure arithmetic; always terminates because w < 32 is bounded, and w=32 always satisfies the condition).

**Checked by.** None needed.

**Tried.** Reached by r1_2.c, r2_2.c, r2_3.c, r2_6.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c; all verdicts "same", no break found.

**Open.** Nothing.

## `ke_mask_sw`

- hash: 74643323cc
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the width w such that a value with no bit outside mask m is non-negative below bit w (i.e., w is one past the highest set bit of m, or 1 if m is zero).

**Needs.** None (pure arithmetic; always terminates because w < 32 is bounded, and w=32 is returned when m has bit 31 set).

**Checked by.** None needed.

**Tried.** Reached by r1_2.c, r2_2.c, r2_3.c, r1_5.c, r1_7.c, r2_6.c (second batch); all verdicts "same", no break found.

**Open.** Nothing.

## `ke_sw`

- hash: d0f97dc008
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the width a value operand is known to be sign-extended from, or 32 when unknown.

**Needs.**
1. `ke->sw[pos]`, `ke->defined[pos]`, `ke->poison[pos]`, and `ke->bits[pos]` are consistent with the IR state (fixpoint converged, no hidden incoming omitted).
2. `ke_imm_sw` and `ke_mask_sw` return correct widths for their inputs.

**Checked by.**
1. NOTHING (hidden-entry omissions not modeled).
2. `ke_imm_sw:122-123` and `ke_mask_sw:131-132` (pure arithmetic, always correct).

**Tried.** Reached by r1_2.c, r2_2.c, r2_3.c, r2_5.c, r2_6.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c; all verdicts "same", no break found. The hidden-incoming condition was not exercised.

**Open.** The hidden-entry condition (Need 1) was not tested by any program.

## `ke_max`

- hash: 6ff776cc40
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the maximum of two integers.

**Needs.** None (trivial).

**Checked by.** None needed.

**Tried.** Reached by r1_1.c, r1_2.c, r2_2.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c; all verdicts "same".

**Open.** Nothing.

## `ke_load_mask`

- hash: 7e4f003563
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the zero-extension mask for a narrow load operand (0xFF for INT8, 0xFFFF for INT16, KE_ALL otherwise).

**Needs.** None (trivial lookup guarded by the caller's `is_complex` and `is_unsigned` checks).

**Checked by.** None needed (the function's own L161-162 guard rejects non-unsigned/complex operands before calling ke_width_mask).

**Tried.** Reached by r1_1.c, r2_2.c, r2_3.c, r1_3.c, r1_5.c; all verdicts "same". The narrow-type branch (L163) was not taken in most programs.

**Open.** Nothing.

## `ke_smear`

- hash: 6a40dbddb8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns a mask with every bit at or below the highest set bit of m (fills all lower bits).

**Needs.** None (pure bit manipulation; the standard fill algorithm is correct for all uint32_t inputs).

**Checked by.** None needed.

**Tried.** No program reached this function (listed as "did not run" in every verdict).

**Open.** No program exercised this function. It is called from `ke_transfer` for UDIV/UMOD operations; no program produced those IR shapes.

## `ke_read_imm`

- hash: dffe1209cd
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Reads a scalar32 immediate value from an operand into *out, returning 1 on success or 0 if the operand is not a plain scalar32 immediate.

**Needs.** None (the function's own guards at L179 correctly reject non-immediate, lval, symbol, and non-scalar32 operands).

**Checked by.** None needed (self-guarding).

**Tried.** Reached by r1_1.c, r2_2.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c; all verdicts "same", no break found.

**Open.** Nothing.

## `tcc_ir_ret_zext_mask`

- hash: 1ca8f1d550
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the zero-extension mask for a given return class index (masked to 2 bits).

**Needs.**
1. `ke_ret_masks[4]` is correctly defined as {KE_ALL, 1, 0xFF, 0xFFFF}.

**Checked by.**
1. `source/ir/known_ext.c:186` (the table is a static constant in the same file).

**Tried.** No program reached this function (listed as "did not run" in every verdict).

**Open.** No program exercised this function. It is called from the front end (`ret.c:36`) and from `irexec.c:2077`; no program triggered a call path that reached it.

## `ke_ret_class`

- hash: 34ba730c5d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the narrowest return class (1, 2, or 3) whose mask covers all bits in m, or 0 if none does.

**Needs.**
1. `ke_ret_masks[4]` is correctly defined.

**Checked by.**
1. `source/ir/known_ext.c:186` (static constant, same file).

**Tried.** Reached by r1_1.c, r1_2.c, r2_2.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c, r1_4.c, r1_5.c, r1_7.c; all verdicts "same", no break found.

**Open.** Nothing.

## `ke_direct_callee`

- hash: 9e5542538a
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the Sym* of a directly-called function when the call provably reaches this TU's definition (internal or non-default visibility, not weak, addend zero).

**Needs.**
1. The callee operand is a valid SYMREF with a valid pool entry.
2. The symbol is a function type with a valid type reference.
3. The symbol is not weak.
4. The symbol is static or has non-default visibility (so the definition in this TU is the one reached).
5. The pass "ra:known_ext_call" is not disabled.

**Checked by.**
1. L206-209 checks tag, lval, and pool entry.
2. L212 checks VT_FUNC and type.ref.
3. L212 checks f->a.weak.
4. L214 checks VT_STATIC and visibility.
5. L206 checks tcc_ir_opt_pass_disabled.

**Tried.** Reached by r2_2.c, r1_5.c, r2_6.c (second batch); all verdicts "same", no break found. The alias/weak condition (Need 3-4 interaction with a different reached definition) was not exercised.

**Open.** The alias-symbol path (a published class for a symbol whose calls reach a different definition) was not tested by any program. r1_4.c was rejected by the compiler.

## `ke_bfi_field`

- hash: b44de514b7
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns whether a BFI instruction is a plain 32-bit bitfield insert, extracting lsb and width.

**Needs.**
1. `tcc_ir_bfi_params_at` returns the correct params for the instruction.
2. Width > 0 and lsb + width <= 32.
3. All three operands (dest, src1, src2) are 32-bit (not 64-bit).

**Checked by.**
1. `source/ir/tccir_operand.c:1345` (reads ir->bfi_params by index).
2. L225 checks the constraints.
3. L230 checks !irop_is_64bit for all three.

**Tried.** No program reached this function (listed as "did not run" in every verdict).

**Open.** No program exercised this function. No program produced a BFI IR shape that the pass analyzed.

## `ke_writes_operands`

- hash: d8b5b697da
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns whether an instruction op may write to operand slots beyond its plain destination (post-increment bases, inline asm).

**Needs.** None (trivial predicate on the op enum value).

**Checked by.** None needed.

**Tried.** Reached by all programs that ran the pass; all verdicts "same".

**Open.** Nothing.

## `ke_slot`

- hash: f398e9f21e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the IROperand at slot s of an instruction (dest, src1, src2, or the fourth operand for MAC/indexed/select ops).

**Needs.**
1. `irop_config[q->op]` correctly describes the operand layout for the op.
2. `q->operand_base` is a valid index into `ir->iroperand_pool`.

**Checked by.**
1. `source/ir/tccir.h:1751-1778` (tcc_ir_op_get_dest/src1/src2 check has_dest/has_src1/has_src2 and bounds).
2. `source/ir/tccir.h:1751-1778` (bounds-check operand_base against pool_count).

**Tried.** Reached by all programs that ran the pass; all verdicts "same". Line 463 (the fourth-operand path for MAC/indexed/select) was not reached in most programs but was reached in r2_2.c and r2_6.c (second batch).

**Open.** Nothing.

## `ke_plain_def`

- hash: 75fe6a7177
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the TEMP position defined by a plain (register) destination operand, or -1 if the destination is not a modeled TEMP.

**Needs.**
1. `irop_config[q->op].has_dest` correctly indicates whether the op has a destination.
2. The destination operand's fields (is_lval, is_llocal, tag) are correctly set.

**Checked by.**
1. L470 checks has_dest.
2. L473 checks is_lval, is_llocal, tag.

**Tried.** Reached by all programs that ran the pass; all verdicts "same".

**Open.** Nothing.

## `ke_ext_operand`

- hash: 44f34a1046
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the TEMP position of X and sets *src and *mask when q is `X AND #m` (either operand order) or `X UBFX #0,#w`, a plain 32-bit zero-extension of a TEMP; otherwise -1.

**Needs.**
1. q is AND or UBFX, with no barrel shift, 64-bit dead-half or zero-half side table entry, so its operands mean what they show.
2. The dest is a plain, non-lval 32-bit-or-narrower VREG.
3. UBFX: lsb is 0, the width is 1..31, no HI_HALF flag (the high word of a 64-bit source), so *mask is (1<<w)-1.
4. AND: exactly one operand is a plain scalar immediate, not a symbol or lval, and *mask is its 32-bit value.
5. The other operand is a non-lval, non-llocal, non-64-bit scalar VREG.
6. That VREG is a TEMP below ke->nt, so the callers' arrays can be indexed with the position.
7. UBFX bits of k other than lsb, width and HI_HALF (bits 10-11, 13+) are zero.

**Checked by.**
1. 485 (the three side tables); 483 (op).
2. 490 (is_lval, tag VREG, ke_is_scalar32). Whether the dest is a TEMP or has one definition is left to the callers (known_ext.c: ke_plain_def at 726).
3. 495 (HI_HALF, lsb, width != 0), 497. Width 32 has the encoding 0 and is refused.
4. 499-505 with ke_read_imm at 179 (lval, sym, tag IMM32, scalar32); 508 rejects imm-imm because the tag is not VREG.
5. 508.
6. 510-512 (ke_temp_pos, 85-88).
7. NOTHING. Every producer I saw (shift64_extract_ubfx.c:173, the fusions) writes only lsb|width<<5|HI_HALF.

**Tried.**
- out/a1.c, a4.c: AND 0xFF/0xFFFF of sign- and zero-extended chars and shorts, phis, loops, 64-bit truncations: same.
- out/a2.c, a3.c, a5.c: UBFX shapes ((x>>k)&m, (x<<a)>>a, bitfields, unions), repeated extensions that the CSE path joins, and mask > known bits: same.
- out/b1.c: AND with a shifted operand (barrel), 64-bit AND/shift halves, a negative imm of INT8 type: same.
- Line 486, the dead-half and zero-half cases, ran (b1.c) with no wrong result. Lines 495-497 and 501-509 were not all reached in every program; 501-504 (imm in src1) were never reached at -O1/-O2, probably canonicalised earlier.

**Open.**
- Weak: the function is small, and the judge ran it with no miscompile. Line 501-504 (imm first) never ran. Line 512 (the operand is not a TEMP below ke->nt: refused) ran in a2-a5 (verdicts), not in a1/b1.
- The soundness of the facts the callers draw from the result (ke.bits, ndefs, the narrow-load rewrite at 940) is not reviewed here.

## `ke_ret_type_ok`

- hash: e18f51e353
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns whether a function's return type is one whose r0 a published return class may describe (integer of at most a word, or composite of at most a word).

**Needs.**
1. The function symbol is valid (non-null, has type.ref, not naked).
2. The return type is not vector or complex.
3. The return type is an integer (VT_BYTE/SHORT/INT/BOOL) or a struct of size <= 4.
4. The function is static or has non-default visibility (matching ke_direct_callee's requirement).

**Checked by.**
1. L522-523 checks null, type.ref, naked.
2. L528 checks VT_VECTOR/VT_COMPLEX.
3. L531-533 checks btype and type_size.
4. L525-526 checks visibility.

**Tried.** Reached by r1_1.c, r1_2.c, r1_3.c, r2_1.c, r2_2.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c, r1_4.c, r1_5.c, r1_6.c, r1_7.c; all verdicts "same", no break found. The struct path (L533) was not reached in most programs; it was reached in r2_2.c and r1_3.c (second batch) but did not produce a wrong result.

**Open.** The small-struct padding condition (struct returned in r0 with arbitrary padding bits not modeled by the mask engine) was not tested by any program. The reviewer's analysis identifies this as an open path.

## `ke_body_returns`

- hash: 5b58f1b10a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Returns 1 and the union of the bits r0 may hold when every way out of the body is a RETURNVALUE; the caller turns it into ret_zext_class, which direct callers then trust to skip an extension.

**Needs.**
1. Every exit of the function is a RETURNVALUE (no RETURNVOID, inline asm or __builtin_return that sets r0, no fall-off at the end).
2. A JUMP/JUMPIF to the end (target >= n) is a fall-off, unless it is a dead jump right after a RETURNVALUE.
3. The last live instruction is a terminator (and at least one RETURNVALUE exists).
4. A hidden entry (computed goto, switch table target) does not enter past the end.
5. The mask of each returned operand is complete: lvals, 64-bit, undefined or poisoned temps, symbol and non-scalar immediates give KE_ALL.
6. Every RETURNVALUE is visited: NOPs skipped, none counted twice or lost.

**Checked by.**
1. 555-558 (asm, builtin return, RETURNVOID return 0); 559-562 collects returns.
2. 565-566.
3. 573-575.
4. NOTHING for SWITCH_TABLE entries (574 accepts a last SWITCH_TABLE without checking its targets).
5. 560 via ke_val 100-110 (callee, not reviewed further).
6. 553-554, 559-562.

**Tried.**
4. out/a1.c, a2.c, d1.c: dense switches with and without default, computed goto, unreachable default; same.
5. out/a1.c, a2.c, b1.c: returns of narrow loads, phis, loops, bool and short returns, then (unsigned char) casts and plain use in callers; same.
2/3. out/b1.c, b2.c, d1.c: noreturn tails (exit, abort, trap), infinite loops, goto to a final return, asm in body; same.

**Open.**  Line 566 (a JUMP/JUMPIF to the end) never ran: the frontend seems to always end with a return, so the fall-off checks at 566 are untested. Lines 555 and 558 ran only in b1.c and b2.c (inline asm); BUILTIN_RETURN and RETURNVOID returns were never reached because the function is only used for functions that return a value. ke_val and the mask producers were not reviewed. No miscompile found; weak: the code hardly ran for the fall-off paths.

## `ke_reg_ext_operand`

- hash: ff1c7cf5e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Recognises `SBFX #0,#w` or a non-lval narrow (INT8/INT16) LOAD of a TEMP vreg as a sign/zero extension; returns the TEMP's position and fills in width and signedness, else -1. The caller turns it into a copy when the TEMP's known bits/sign width already fit.

**Needs.**
1. q is an SBFX or LOAD, not an op whose operands carry side data (barrel shift, shift64 dead half, zero half64, bfi params).
2. dest is a plain 32-bit-or-narrower vreg value (not lval/complex), so the rewrite to ASSIGN is well typed.
3. src1 is a plain 32-bit TEMP vreg, not lval, llocal, complex or 64-bit.
4. SBFX: lsb is 0 and src2 is a real immediate; the width read matches what the emitter uses (0 means 8).
5. LOAD: the operand type is INT8/INT16 and signedness comes from the operand's is_unsigned, as the emitter reads it.
6. The TEMP position is inside the analysed range (ke->nt).

**Checked by.**
1. 586-590
2. 593
3. 595, 615-616 (ke_temp_pos)
4. 600 (ke_read_imm, lsb test), 602-604 (mirrors arm-thumb-alu.c:1912-1914)
5. 609-613
6. 615-616 (ke_temp_pos, line 88)

**Tried.**  Programs in out/ (a1..a4, b1): known-range ints (masks, shifts, phi/loop values, bitfields, narrow loads, 64-bit halves, add/sub/mul/or/xor/mod of masked values) cast to signed/unsigned char and short. All "same" at every level; no hit.

**Open.**  Weak: the code ran only 20-26 of 30 lines. Never run: line 590 (the four side-data guards returning -1), 604 (SBFX width 0 -> 8 default), 611 (LOAD at a non-8/16 type). Condition 1 and the width-0 default of condition 4 are NOTHING by test; their guards are read, not exercised. An SBFX with width 32 (encoded as 0) would be read as 8, but I found no producer of it. Whether the ASSIGN rewrite of a 16-bit LOAD of a TEMP is right when the TEMP's sw is exactly the width was not separately probed.

## `ke_bool_select_operand`

- hash: 201f291a54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Recognises `TEST_ZERO X`/`CMP X,#0` immediately followed by `d <- SELECT #1,#0` (NE) / `#0,#1` (EQ) or `d <- SETIF NE`, X a plain 32-bit-or-narrower TEMP; returns X's position and whether the select is the complement. The caller rewrites it to a copy or `X ^ 1` when X is known 0/1.

**Needs.**
1. The matched op is a SELECT/SETIF with a plain TEMP scalar dest.
2. The select is entered only by fall-through from the compare (no jump target on it, none on a NOP between).
3. The compare is the immediately preceding live instruction, so its flags are the ones the select reads.
4. The compare tests X against zero (TEST_ZERO, or CMP with imm 0), with no barrel shift or 64-bit half tricks on either instruction.
5. X is a plain (non-lval, non-llocal, non-64-bit, non-complex) TEMP below ke->nt.
6. Select constants are exactly {1,0} or {0,1}, the condition only NE/EQ, and `flip` is computed right (SETIF only NE, never flip).
7. X is really 0 or 1 where it is read (the caller's job).

**Checked by.**
1. 633 (op, ke_plain_def, ke_is_scalar32 on dest).
2. 633 `q->is_jump_target` for the select only. A NOP between them is skipped at 658 with no jump-target test: NOTHING for that part.
3. 657-663.
4. 636, 663-668.
5. 670-673.
6. 640-656.
7. known_ext.c:983 (ke.poison, ke.defined, bits) in the caller. Not mine to verify here.

**Tried.**
- 2 (NOP in between as a jump target): not tried. I could not build a program that puts a hidden entry between the compare and the select.
- 7: 0/1 sources by `&1`, `>>31`, bool/bitfield loads, phi joins of 1/0/(c&1) and of 1/0/(c&2) or `c&3` (not 0/1), ternary temps, `%2`, `a<2?a:1`, `|`, `^`, 64-bit shift halves, and loops. Programs in out/a*.c to out/e1.c, all "same".

**Open.**  Weak: the code ran (31 of 41 lines, success path included), but no program differed on any level. The SETIF path (644) was reached only by some programs. Hidden entries (computed goto, asm goto) onto a NOP between the compare and the select were not built. Flags liveness after the compare is the caller's job (the test is left for the post-RA cleanup) and was not reviewed. 7 programs in out/, all "same".

## `ke_narrow_load`

- hash: e4f9f6bf16
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: rewrites

**Says.** Rewrites a word LOAD followed by its only use as a byte/halfword AND mask into a direct narrow (byte or halfword) unsigned load.

**Needs.**
1. The mask is 0xFF or 0xFFFF.
2. The source TEMP has exactly one definition and one use.
3. The definition is a LOAD instruction with no barrel shift.
4. The load's memory operand is a non-complex, non-volatile, 32-bit lvalue, and the load's destination btype is INT32.
5. The memory operand is not a special stackoff with non-zero vreg_type.
6. The target is little-endian (so the low bits of a word load correspond to the first bytes).

**Checked by.**
1. L686 checks mask value.
2. L689 checks ndefs and nuses counts.
3. L693 checks op is LOAD and no barrel shift.
4. L696-697 checks lval, complex, btype, volatile.
5. L699-700 checks stackoff special case.
6. NOTHING (assumed by the ARM Thumb-2 target being little-endian; not checked at runtime).

**Tried.** Reached by r2_2.c, r1_5.c, r2_6.c (second batch); all verdicts "same", no break found. The full rewrite path (returning 1) was not reached in any program: the guard at L689 (single def/use) or the load-shape checks rejected candidates before the rewrite was applied.

**Open.** The alias/effective-type condition (whether narrowing a word load to a byte load is observationally equivalent under all aliasing rules) was not tested. The little-endian assumption (Need 6) is guaranteed by the target but not verified by any program.

## `ke_transfer`

- hash: 6fbc88701c
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes the conservative bitmask of bits that instruction `q` may leave set in its plain 32-bit `TEMP` destination (`ke_plain_def >= 0`).

**Needs.**
1. For `TCCIR_OP_BFI` without barrel shift, `bfi_params` specifies `width > 0` and `lsb + width <= 32` with 32-bit operands; otherwise return `KE_ALL`.
2. Any side annotation (`barrel_shift`, `shift64_dead_half`, `zero_half64`, or `bfi_params` on non-`BFI`) invalidates the simple transfer and must return `KE_ALL`.
3. Destination `d` is a 32-bit scalar or `IROP_BTYPE_STRUCT` (`TEMP`); any 64-bit or float/complex `TEMP` is poisoned by the caller.
4. For `ASSIGN`, `s1`'s register image transfers unchanged (`ke_val` returns `KE_ALL` if `s1` is 64-bit, `llocal`, `lval`, or non-scalar32).
5. For `LOAD`, memory loads (`s1.is_lval`) zero-extend iff `s1.is_unsigned && !s1.is_complex`; non-lval narrow `VREG` reads emit `UXTB`/`UXTH`/`LDRB`/`LDRH` (unsigned) or `SXTB`/`SXTH`/`LDRSB`/`LDRSH` (signed, keeping `v` only if `(v & ~(w >> 1)) == 0`).
6. For `LOAD_INDEXED` / `LOAD_POSTINC`, the emitter zero-extends narrow loads according to destination `d` (`ke_load_mask(d)`).
7. For `STORE` into a plain `TEMP` `d`, register-resident writes copy `m`, spilled narrow writes extend by `d`'s type (so a signed narrow `d` with `(m & ~(w >> 1)) != 0` may set upper bits and returns `KE_ALL`).
8. `AND`/`OR`/`XOR`/`SELECT` bound bits bitwise; `SHL`/`SHR`/`SAR` require immediate `k` in `[0, 31]` (and `SAR` requires sign bit 0 in `m`); `UDIV`/`UMOD` bound by `ke_smear` (and `k - 1` when `k > 0`); `UBFX` requires immediate `s2` with `width > 0`.
9. `SETIF`/`BOOL_OR`/`BOOL_AND` return `0` or `1` (`1u`), and `CLZ` returns `0..32` (`<= 0x3Fu`).
10. For `FUNCCALLVAL`, `ke_direct_callee` names this TU's non-weak internal/hidden function whose `func_ret_zext` describes `r0` at all returns (or `ke->self_ret` when `ke->self_ok` on recursive self-calls).

**Checked by.**
1. `known_ext.c:ke_bfi_field` (220-231), 237-244.
2. `known_ext.c`: 246-248.
3. `known_ext.c:tcc_ir_known_ext`: 789-790, 803-811, 861.
4. `known_ext.c:ke_val`: 98-111; `ke_transfer`: 255-256.
5. `known_ext.c`: 263-275; `arm-thumb-mem.c:tcc_gen_machine_load_mop`: 92-153.
6. `known_ext.c`: 276-278.
7. `known_ext.c`: 279-290; `arm-thumb-mem.c:tcc_gen_machine_store_mop`: 632-650.
8. `known_ext.c`: 291-330.
9. `known_ext.c`: 331-336.
10. `known_ext.c:ke_direct_callee`: 204-217; `ke_ret_type_ok`: 520-534; `ke_body_returns`: 542-578; `function.c`: 1819-1821; `ret.c:gfunc_return_keep_zext_promise`: 31-38.

**Tried.**  `out/p07_ke_ops.c`, `out/p11_ke_switch_narrow.c`, `out/p15_ke_bfi_bitfield.c`, `out/p19_ke_params_select.c`, `out/p25_ke_more.c`, `out/p28_ke_store_temp.c`, `out/p32_ke_unused_branches.c`, `out/p35_ke_ret_struct_and_load.c` all judged `same`.

**Open.**  Lines 241 (`!ke_bfi_field`), 248, 264, 273-274, 279, 284-289, 296-297, 315-316, 320, 323, 328, and 341 (`self_ok` recursive call return mask) were not directly executed in `DIR/judge` coverage, though inspected in source.

## `ke_transfer_sw`

- hash: 1701932c3a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes the narrowest bit-width (`1..32`) from whose top bit instruction `q`'s plain 32-bit `TEMP` destination is sign-extended.

**Needs.**
1. Any side annotation (`barrel_shift`, `shift64_dead_half`, `zero_half64`, `bfi_params`) must return `32`.
2. `ASSIGN` preserves `ke_sw(ke, s1)` for 32-bit non-poisoned `TEMP` destinations.
3. `LOAD` returns `32` if `s1` is 64-bit or complex; for `s1.is_lval`, returns `8`/`16` only when narrow signed (`!s1.is_unsigned`); for non-lval `VREG` narrow signed reads (`SXTB`/`SXTH` or `LDRSB`/`LDRSH`), returns `min(ke_sw(ke, s1), w)`.
4. `LOAD_INDEXED` / `LOAD_POSTINC` return `8`/`16` only when `d` is narrow signed (`!d.is_complex && !d.is_unsigned`), else `32`.
5. `STORE` into a plain `TEMP` `d` computes source sign width `sv` (`8`/`16` for narrow signed `s1.is_lval`, else `ke_sw(ke, s1)`), returns `32` if `d` is narrow unsigned, and returns `sv <= w ? sv : 32` if `d` is narrow signed (spilled store truncates/sign-extends by `d`'s width).
6. `AND`/`OR`/`XOR`/`SELECT` preserve sign extension from `max(ke_sw(s1), ke_sw(s2))`.
7. `SAR` by immediate `0 <= k <= 31` yields `max(1, ke_sw(ke, s1) - k)`.
8. `SBFX` with immediate `s2` (`width = (k >> 5) & 0x1F`, defaulting `0 -> 8` per `tcc_gen_machine_sbfx_mop`) yields `min(ke_sw(ke, s1), width)` when `lsb == 0`, else `width` (assuming `lsb + width <= 32`).

**Checked by.**
1. `known_ext.c`: 354-356.
2. `known_ext.c`: 363-364; `tcc_ir_known_ext`: 789.
3. `known_ext.c`: 365-382; `arm-thumb-mem.c:tcc_gen_machine_load_mop`: 92-153.
4. `known_ext.c`: 383-390.
5. `known_ext.c`: 391-413; `arm-thumb-mem.c:tcc_gen_machine_store_mop`: 632-650.
6. `known_ext.c`: 414-418.
7. `known_ext.c`: 419-425.
8. `known_ext.c`: 426-439; `arm-thumb-alu.c:tcc_gen_machine_sbfx_mop`: 1914-1916.

**Tried.**  `out/p07_ke_ops.c`, `out/p11_ke_switch_narrow.c`, `out/p19_ke_params_select.c`, `out/p25_ke_more.c`, `out/p32_ke_unused_branches.c`, `out/p35_ke_ret_struct_and_load.c` all judged `same`.

**Open.**  Lines 356, 370, 386-391, 396-412 (`STORE` narrow), 429, and 432 (`SBFX` width-0 default) were not hit in `DIR/judge` coverage.
