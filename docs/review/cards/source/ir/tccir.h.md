# source/ir/tccir.h

## `tcc_ir_op_is_mac`

- hash: 9c578908e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for every op that carries a fourth accumulator operand at pool[operand_base+3] (MLA, UMAAL, FMA/FMS/FNMS, SMLA<x><y>).

**Needs.**
1. Every op with a pool[+3] accumulator is listed.
2. No op without one is listed (a false yes makes callers read a foreign slot).
3. SMLABB..SMLATT contiguous in the enum, SMUL* excluded.

**Checked by.**
1. tccir.h:293-294 lists MLA, UMAAL, FMA, FMS, FNMS and the SMLA range; the enum (tccir.h:276-283) puts the four SMLA directly after the four SMUL, and the only producers (fma_fusion.c:182, smulxy_fusion.c:190, umaal_fusion.c) are exactly those.
2. same lines; SMULBB..SMULTT are not in the range.
3. enum order, tccir.h:276-283.

**Tried.**  Read the enum, config.c rows ({1,1,1}) and op_props IROP_A_SLOT3 rows; no program, the three op groups are all covered.

**Open.**  Whether a future op with SLOT3 is added without updating this list (op_props.c has IROP_A_SLOT3 but this list is separate).

## `tcc_ir_op_is_fma`

- hash: 9fecce02fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for FMA, FMS, FNMS.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `tcc_ir_op_is_smulxy`

- hash: 27730dd498
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True for SMULBB..SMLATT, the eight halfword multiplies.

**Needs.**  SMUL* and SMLA* contiguous in the enum (tccir.h:276-283: yes).

**Checked by.**  -

**Tried.**  Verifier (claude-opus-5-5): no program can run it: nothing in source/ calls tcc_ir_op_is_smulxy (grep), and v1.c-v3.c did not reach it.

**Open.**  unreachable: dead code, no caller in source/ (grep of tcc_ir_op_is_smulxy over source/: only its definition, ir/tccir.h:303); the rework's rw_r1-rw_r5.c did not run it either.

## `tcc_ir_smulxy_halves`

- hash: 26c8c616fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the two-bit selector of a halfword multiply: bit 1 = top half of src1, bit 0 = top half of src2.

**Needs.**
1. op is one of the eight ops.
2. Enum order is BB, BT, TB, TT for both SMUL and SMLA, SMLABB at SMULBB+4.
3. The fuser builds the op with the same layout.

**Checked by.**
1. codegen.c:5411 and 5420 call it only in the SMUL*/SMLA* cases.
2. tccir.h:276-283: BB,BT,TB,TT then BB,BT,TB,TT, so (op-SMULBB)&3 is right for SMLA too.
3. smulxy_fusion.c:190 `base + (ha<<1) + hb`, ha for src1, same encoding.

**Tried.**  Compared the formula with fuser and enum by reading; no program.

**Open.**  Whether the machine side maps the bits to N/M as stated (not read).

## `tcc_ir_remat_imm`

- hash: 726de10f5d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Binary search of the (position, imm32) table for a remat_kind 1 temp; returns its constant, 0 if absent.

**Needs.**
1. The table is sorted ascending by position.
2. The vreg is a TEMP whose remat_kind is 1 (callers check; a miss gives a silent 0).
3. The table is not freed/stale when queried.
4. The constant fits int32 (it is IMM32).

**Checked by.**
1. regalloc_entry.c:640-705 fills it in loop order t=0..nt-1 (ascending).
2. machine_op.c:342 and cross_jump.c:502 test interval->remat_kind first.
3. Freed at state.c:67/275 and regalloc_entry.c:631 together with the size reset to 0 (empty table gives 0).
4. regalloc_entry.c:690 requires tag IMM32 and btype INT32.

**Tried.**  Read the filler and both callers; no program. Verifier: v2.c (8 hashes with large constants in a loop) and v3.c (nine call results live with nine large constants) did not reach it either: a spilled single-def IMM32 temp did not arise. Rework 2026-12-10: rw_r1.c (constants stored in a loop under pressure), rw_r2.c (constant arguments between calls), rw_r3.c (64-bit constants in a loop), rw_r4.c (identical switch tails for cross_jump.c:502): same, not reached (the constants stay immediate operands; no `T <- #imm` ASSIGN survives to allocation). rw_r5.c, tests/ir_tests/394_fuzz_barrel_shift_imm_remat_drop.c with its plain `char` made `unsigned char` (the original gives `o0` only from ARM's unsigned plain char against the hosts' signed one, not a bug): same, 9 of 11 lines ran (not 1375-1377: the descending step and the not-found return), so the search found its row (Needs 1, 2, 4 met on that path).

**Open.**  The not-found return (a remat_kind 1 temp with no row, which would give a silent 0) and the descending branch did not run; grep shows the filler regalloc_entry.c:695-702 is the only place setting remat_kind=1, always with a row.

## `tcc_ir_access_is_volatile`

- hash: f1bee4071d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Answers whether a memory access operand may be volatile: only if the function touches volatile at all and the operand lacks the NONVOLATILE mark.

**Needs.**
1. func_has_volatile_access is set whenever any volatile access exists in the function (else a volatile one answers 'no').
2. The operand passed is the deref/base operand that carries the mark.

**Checked by.**
1. Set by the front end (not in this group); NOT read here.
2. Callers' choice; comment lines 1380-1391 describe the contract.

**Tried.**  Open reports on volatile (licm-*, and64-narrow, dead-vla) are callers that do not ask this function, not defects of it.

**Open.**  Where func_has_volatile_access is set (e.g. volatile through an inline-asm memory operand or a volatile cast of a pointer created in an inlined callee) was not read.

## `tcc_ir_opt_pass_disabled`

- hash: 50fa8ee8f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Stub, always 0, used only when CONFIG_TCC_DEBUG_ENV is 0 (tccir.h:1414-1417); otherwise the real TCC_DISABLE_PASS lookup in source/opt/util/pass_disable.c:23 is declared instead.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  Verifier: the judge's compiler is built with CONFIG_TCC_DEBUG_ENV (TCC_DISABLE_PASS works there), so this inline stub is never compiled into it; v1.c-v3.c did not reach it.

**Open.**  unreachable: compiled out of every judged target. The stub exists only under CONFIG_TCC_DEBUG_ENV=0 (ir/tccir.h:1414-1421, set by Makefile:91-93 CONFIG_debugenv=no, which build_rootfs.sh passes for the on-device compiler); the judge's armv8m/x86_64 coverage compilers keep the knobs (TCC_DISABLE_PASS works in tcc_run) and link pass_disable.c instead. Rework 2026-12-10: rw_r1-rw_r5.c list it under 'did not run'.

## `tcc_ir_variadic_reg_save_base`

- hash: bdf4394d8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frame offset of the r0 save of a variadic function: -20 with a static chain, else -16.

**Needs.**  has_static_chain agrees with the prologue layout (arm-thumb-frame.c:557 and params.c:708 both use this one function).

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `tcc_ir_op_get_dest`

- hash: e788160302
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the dest operand of q, or IROP_NONE if the op has none or the slot is past the pool.

**Needs.**
1. Dest is at pool[operand_base] when has_dest.
2. Bounds against the pool count.

**Checked by.**
1. irop_config[q->op].has_dest, line 1753.
2. line 1755.

**Tried.**  Read only; callers all guard with has_dest too.

**Open.**  none

## `tcc_ir_op_get_src1`

- hash: 3427b5b711
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns src1 at pool[operand_base + has_dest], or IROP_NONE.

**Needs.**
1. Offset skips the dest only if present.
2. Bounds against the pool count.

**Checked by.**
1. line 1764.
2. line 1765 (uint32 compare of base+off).

**Tried.**  Read only.

**Open.**  none

## `tcc_ir_op_get_src2`

- hash: 51bb41f3a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns src2 at pool[operand_base + has_dest + has_src1], or IROP_NONE.

**Needs.**
1. Offset skips dest and src1 if present.
2. Bounds.

**Checked by.**
1. line 1774.
2. line 1775.

**Tried.**  Read only. Note an op with has_src2 but not has_src1 would put src2 in the src1 slot; config.c has no such row that I saw (not enumerated).

**Open.**  none

## `tcc_ir_quad_operand_words`

- hash: 07b6c19f62
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of pool words of q that hold operands (dest, src1, src2, plus the accumulator), clipped to the pool.

**Needs.**
1. Every op with an accumulator word counts 4: MLA, FMA, FMS, FNMS, SMLA* and UMAAL.
2. Clipping to the pool end.

**Checked by.**
1. NOTHING for UMAAL: line 1797 omits it although tcc_ir_op_is_mac (line 293) and config.c:25 say its accumulator is at pool[+3]; n is 3 for UMAAL. Not reachable: UMAAL is made by ra:umaal (regalloc_entry.c:3423), after licm.c and branch.c, the only three callers, ran.
2. lines 1800-1801.

**Tried.**  Read the three callers and the pass order; no program: a program cannot reach UMAAL in licm/branch because they run before ra:umaal.

**Open.**  Whether a later caller runs after ra:umaal; fix is to use tcc_ir_op_is_mac(q->op) at line 1797.

## `tcc_ir_vreg_is_real`

- hash: 6dd43027fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when v encodes a VAR, TEMP or PARAM vreg with no bits outside the vreg word.

**Needs.**
1. Type field 1..3 are exactly VAR, TEMP, PARAM.
2. Flag bits above the word mask are clear.

**Checked by.**
1. line 1850-1851 (type-1 < 3), comment names them; TCCIR_VREG_TYPE values not re-read.
2. line 1851 mask test.

**Tried.**  Read only.

**Open.**  Enum values of TCCIR_VREG_TYPE_* not checked against 1..3.

## `tcc_ir_op_dest_is_vreg`

- hash: 529b3e246d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when q has a dest slot whose vreg word equals v (counting a deref/store through v as a hit).

**Needs.**
1. IROP_CFG_BYTE bit 0 is has_dest.
2. operand_base indexes inside the pool.
3. The compare ignores lval/offset flags (conservative: a write through v counts).

**Checked by.**
1. line 1862 uses the first byte of IRRegistersConfig.
2. NOTHING here (no bound check), callers pass live quads whose operands were pushed.
3. IROP_SLOT_HOLDS masks to the vreg word, caller comment regalloc_post.c:978.

**Tried.**  Read only; a false yes only blocks a rewrite.

**Open.**  Layout assumption that has_dest is the low bit of the config byte (static assert not looked for).

## `tcc_ir_op_src1_is_vreg`

- hash: 4c591d5623
- status: draft
- report: inplace-arith-ignores-mla-accum.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when q has a src1 slot whose vreg word equals v.

**Needs.**
1. cfg bit 1 is has_src1, bit 0 has_dest.
2. No bound check.
3. Accumulator not covered: callers must use is_mac/accum separately.

**Checked by.**
1. line 1867-1869.
2. as dest_is_vreg.
3. regalloc_post.c:985 does; vreg_def_use.c:237 only src1/src2 (that pass is for pre-RA, where MLA reads... see dtc/inplace reports).

**Tried.**  Read only.

**Open.**  vreg_def_use.c:237 single-use counter ignores the MLA accumulator; covered by inplace-arith-ignores-mla-accum.md for a caller.

## `tcc_ir_op_src2_is_none`

- hash: c4a8b46961
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether src2 of q is IROP_NONE (absent or out of pool). Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_dest_needs_pair`

- hash: 59ff572720
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns irop_needs_pair of the dest operand (64-bit value in a register pair). Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src2_tag`

- hash: 287432bc69
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the encoding tag of src2. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_dest_is_lval`

- hash: dab7638d4d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the is_lval bit of dest. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src1_is_lval`

- hash: bae0006bdb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the is_lval bit of src1. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src2_is_lval`

- hash: 2348c57244
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the is_lval bit of src2. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src1_is_sym`

- hash: 83bb17cd13
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns irop_is_sym of src1. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src2_is_sym`

- hash: 07c1faad41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns irop_is_sym of src2. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_dest_is_local`

- hash: 9f22aa2e98
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns irop_is_local of dest. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src1_is_local`

- hash: 2ada520bab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns irop_is_local of src1. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_dest_u_imm32`

- hash: 61c3b892a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the raw u.imm32 word of dest (jump target index). Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src1_is_imm`

- hash: b8bfbae1c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns irop_is_immediate of src1. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src2_is_imm`

- hash: 5bb444ca81
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns irop_is_immediate of src2. Trivial: a getter over tcc_ir_op_get_*, which yields IROP_NONE for an absent or out-of-pool slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial; the getter's has_* and pool-count tests give the safe NONE/zero answer)

**Tried.**  out/v1.c (added in verification: loops, locals, globals, long long, immediates): same, every line of this function ran

**Open.**  nothing

## `tcc_ir_op_src2_is_vreg`

- hash: 7f75a6fddf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when the op has a src2 slot and that pool slot's vr word (type+position bits) equals v, without decoding.

**Needs.**  1. v is a real vreg (type VAR/TEMP/PARAM, no stray bits); a v of type 0 or -1 must not match constant words.
2. The bit layout of IRRegistersConfig is has_dest=bit0, has_src1=bit1, has_src2=bit2 of byte 0 (sizeof 1).
3. src2's pool slot is operand_base + has_dest + has_src1, and lies inside iroperand_pool (count).
4. A slot that holds src2 as an immediate or symbol never carries type bits 1..3 in vr.
5. Matching on the masked word equals irop_get_vreg(src2)==v (also for is_lval/deref operands, which still name the vreg).

**Checked by.**  1. NOTHING in the function; the comment at tccir.h:1840-1844 puts it on callers; tcc_ir_vreg_is_real exists but callers (vreg_def_use.c:237, regalloc_post.c:983/1423) pass vregs taken from defs. A v of 0/-1 can never equal a masked word with type 1..3 only if v has type bits; v=-1 has bit 31 set, never equals a masked word.
2. tccir.h:1855 comment and the bitfield order; holds on little-endian GCC/clang/tcc hosts and ARM.
3. Offset formula is the same as tcc_ir_op_get_src2 (tccir.h:1774), but the pool_count bound test of tcc_ir_op_get_src2 (1775) is absent: NOTHING. Relies on every quad having all its configured slots in the pool.
4. tccir_operand.h: type 0 / NEG encoding for non-vreg operands (vr word type 0 or 7, masked 7 != 1..3).
5. Same mask definition as irop_get_vreg_w; positions equal.

**Tried.**  3: not attacked; a quad with fewer pooled operands than its config would need a corrupt IR, none known. o1.c (verification, 2026-12-10: loops, switch, struct return, 64-bit multiply) ran all 4 lines under the judge: same.

**Open.**  Whether any caller passes a v that is not real (0 or a vreg with type 0). Whether quads whose operands were dropped (NOP-ed, op changed in place without re-packing the pool) keep config consistent with pool layout. Not tested at all.

## `tcc_ir_op_dest_vreg`

- hash: c873127e6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_vreg of the dest operand (negative when absent or not a vreg).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_src1_vreg`

- hash: 040f20177c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_vreg of the src1 operand (negative when absent or not a vreg).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_src2_vreg`

- hash: e1812f6102
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_vreg of the src2 operand (negative when absent or not a vreg).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_get_src1_or_2`

- hash: 74c2127a2b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns src2 if pick_src2 else src1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_get_dest_or_src1`

- hash: 48a48b58cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns src1 if pick_src1 else dest.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_get_slot`

- hash: 5eb94263c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Operand 0 dest, 1 src1, any other number src2; each getter returns IROP_NONE for an absent slot.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  The 'anything else is src2' default means a bad slot number silently reads src2.

## `tcc_ir_op_dest_has_vreg`

- hash: e2a5fbeb92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_has_vreg of the dest operand (0 when the slot is absent).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_src1_has_vreg`

- hash: 8f7f908da8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_has_vreg of the src1 operand (0 when the slot is absent).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_src2_has_vreg`

- hash: 6bc558963b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_has_vreg of the src2 operand (0 when the slot is absent).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_ir_op_dest_btype`

- hash: c21ccea137
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_btype of the dest operand (IROP_NONE's btype when absent).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  A caller that does not check has_dest reads the btype of IROP_NONE.

## `tcc_ir_op_src1_btype`

- hash: 5c01f8cb54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_btype of the src1 operand (IROP_NONE's btype when absent).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  A caller that does not check has_src1 reads the btype of IROP_NONE.

## `tcc_ir_op_src2_btype`

- hash: 664036681f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_btype of the src2 operand (IROP_NONE's btype when absent).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  A caller that does not check has_src2 reads the btype of IROP_NONE.

## `tcc_ir_op_dest_imm32`

- hash: 14142459d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_imm32 of the dest operand; on a non-immediate operand it is the raw union word.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  Callers must test is_imm first (rmw_byte_clear.c does; switch_head.c/abort_tail_merge.c read the jump target of a dest that is always an immediate). On LP64 an I64 pool operand is read through the pool; not relevant for ARM.

## `tcc_ir_op_src2_imm32`

- hash: 916d6c840c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns irop_get_imm32 of the src2 operand; on a non-immediate operand it is the raw union word.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  Callers must test is_imm first (rmw_byte_clear.c does; switch_head.c/abort_tail_merge.c read the jump target of a dest that is always an immediate). On LP64 an I64 pool operand is read through the pool; not relevant for ARM.
