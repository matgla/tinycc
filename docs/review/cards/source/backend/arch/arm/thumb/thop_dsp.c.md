# source/backend/arch/arm/thumb/thop_dsp.c

## `pkhbt_emit`

- hash: a38d5bbf7f
- status: draft
- report: asm-shift-by-register-encoded-as-immediate.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Ors the PKHBT/PKHTB T32 fields into base: rd[11:8], rn[19:16], rm[3:0], shift low 2 bits at [7:6], high 3 bits at [14:12], tb (bit 5) = shift type is ASR.

**Needs.**  1. shift type is LSL (PKHBT, 0..31) or ASR (PKHTB, 1..32), mode is immediate
2. shift value in range for its type (ASR #32 is stored as 0)
3. rd, rn, rm are not SP/PC (UNPREDICTABLE)

**Checked by.**  1. thop_shapes_def.h THOP_SHAPE_PKH shift_allowed LSL|ASR; arm-thumb-asm.c: thumb_pkhbt_opcode checks the type but not shift.mode
2. NOTHING (value is masked: lsl #32 -> 0, #33 -> 1, #100 -> LSL #4; asr #33 -> asr #1)
3. NOTHING (THOP_SHAPE_PKH has no rd_con/rn_con/rm_con; `pkhbt sp,r1,r2` and `pkhbt pc,r1,r2` assemble)

**Tried.**  Assembled with armv8m-tcc -c: `pkhbt r0,r1,r2,lsl #32` -> 0002eac1 (silently LSL #0), `lsl #33` -> 0042eac1 (LSL #1), `lsl #100` -> 1002eac1 (LSL #4), `pkhtb ... asr #33` -> 0062eac1 (ASR #1), `pkhbt r0,r1,r2,lsl r3` -> 00c2eac1 (register shift dropped, plain pkhbt; wait: that is LSL #3 field 0x00c2? bits 7:6=3, so it encodes LSL #3 from the register number, not r3's value). `pkhbt sp/pc,...` accepted. Valid encodings lsl #31 -> 70c2eac1 right. p1.c (valid pkhbt lsl #31/#9, pkhtb asr #32/#13 against a C model): 6 of 6 lines ran, same at -O0..-Os (verification 2026-12-10). arm-none-eabi-as encodes `lsl #32` -> LSL #0 and `asr #33` -> ASR #1 exactly as tcc does, so 2. is no divergence; it rejects `lsl r3`, which tcc encodes as LSL #3: asm-shift-by-register-encoded-as-immediate.md (judge `o0`).

**Open.**  1. (mode) is asm-shift-by-register-encoded-as-immediate.md (the register shift; the same in add/and, so the fix belongs in the asm operand dispatch). 3. (SP/PC operands, UNPREDICTABLE) not judged. pkhtb asr #0 is turned into asr #32 (field 0) by the generic path; GNU as treats #0 differently, not checked.

## `th_dsp_lookup`

- hash: 5c9c13010b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Index of the descriptor named `name` in th_dsp_descs, or -1.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  d1.c, d2.c: 4 of 5 lines ran (not 75, an unknown name), same (verification 2026-12-10).

**Open.**  nothing

## `th_dsp_form_of`

- hash: e5892821fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Returns the form of descriptor `op`.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  d1.c (sxtb16/ssat16), d2.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  op unchecked against TH_DSP_COUNT; callers pass values from th_dsp_lookup or enum constants

## `th_dsp_name`

- hash: 7effc5e9d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Returns the mnemonic of descriptor `op`.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  d2.c (`smuad r0, r1`): `'smuad' takes 3 operands` as expected, 2 of 2 lines ran (verification 2026-12-10).

**Open.**  nothing

## `th_dsp_emit`

- hash: e075c5ca54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Emits one table-less variant {shape, descriptor base} of `op` through thop_emit with the given args.

**Needs.**  1. op < TH_DSP_COUNT
2. shape matches the op's form

**Checked by.**  1. callers pass enum constants or th_dsp_lookup results (arm-thumb-asm.c: asm_opcode, arm-thumb-alu.c)
2. each public wrapper passes the shape of its form; arm-thumb-asm.c: thumb_dsp_opcode switches on form_of(op); arm-thumb-alu.c picks smul/smla tables

**Tried.**  d1.c (smlabt, smlaltb, smuad, ssat16, sxtb16, sxtab16 against C models): 3 of 3 lines ran, same at -O0..-Os (verification 2026-12-10).

**Open.**  smla_ops/smul_ops tables in arm-thumb-alu.c not read.

## `th_dsp_reg3`

- hash: ef54486c4b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Emits a three-register DSP op (rd, rn, rm) using shape DSP_REG3.

**Needs.**  1. op is a REG3/QARITH form
2. registers are 0..15

**Checked by.**  1. thumb_dsp_opcode form switch; arm-thumb-alu.c uses smul_ops
2. thop_emit_in place widths (not read)

**Tried.**  d1.c (smuad): 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  DSP_REG3 has no rd/rn/rm constraints, so `sel sp,..` is accepted; UNPREDICTABLE only, not tried.

## `th_dsp_reg4`

- hash: ea9760a2ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Emits a four-register DSP op using shape DSP_MLA (ra at bits [15:12]).

**Needs.**  1. op has Ra field (REG4 form)
2. regs not SP/PC

**Checked by.**  1. thumb_dsp_opcode form switch
2. DSP_MLA rd/rn/rm_con REG_NOT_SP|PC; ra has NO constraint

**Tried.**  d1.c (smlabt): 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  ra_con missing in THOP_SHAPE_DSP_MLA: `smlabb r0,r1,r2,sp` / `pc` is accepted (Ra = PC would mean the multiply-only form). Not run through the judge: invalid source only.

## `th_dsp_long`

- hash: fb5ef10b67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Emits a long multiply-accumulate; maps RdLo to ra and RdHi to rd.

**Needs.**  1. argument order rdlo, rdhi matches asm operand order
2. rdlo != rdhi
3. no SP/PC

**Checked by.**  1. thumb_dsp_opcode passes ops[0], ops[1] in that order; matches the 'rd is RdHi, ra is RdLo' comment in thop_shapes_def.h
2. NOTHING
3. DSP_LONG *_con all set

**Tried.**  `smlalbb r0,r1,r2,r3` -> fbc2 0183: RdLo=r0 at [15:12]=0, RdHi=r1 at [11:8]=1, correct. `smlalbb sp,...` rejected. d1.c (smlaltb with a negative 64-bit accumulator): 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  rdlo == rdhi (UNPREDICTABLE) not tried.

## `th_dsp_sat16`

- hash: 207b871330
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Emits SSAT16/USAT16; SSAT16's 1..16 is turned into the 0..15 field.

**Needs.**  1. SSAT16 sat in 1..16
2. USAT16 sat in 0..15
3. rd/rn not SP/PC

**Checked by.**  1. line 113
2. IMM_RAW width 4 in THOP_SHAPE_DSP_SAT16 (not this function)
3. shape rd_con/rn_con

**Tried.**  asm: `ssat16 r0,#0`, `#17`, `usat16 r0,#16`, `#-1` all give "invalid operands" (correct). d1.c (ssat16 #8, saturating and not): 5 of 6 lines ran (not 114), same (verification 2026-12-10).

**Open.**  Line 114 returns {0,0} and the caller turns that into an error; other callers of th_dsp_sat16 (none outside asm) would get a size-0 opcode.

## `th_dsp_extend16`

- hash: 313a9783f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Emits SXTB16/UXTB16/SXTAB16/UXTAB16 with an optional ROR whose amount goes into bits [5:4]; for the non-add form forces rn = 15.

**Needs.**  1. ror in {0,8,16,24}
2. ror is an immediate
3. rd and rm not SP/PC

**Checked by.**  1. IMM_RAW width 2 scale 3 in the shape: `uxtb16 r0,r1,ror #4` and `ror #32` -> invalid operands
2. thumb_dsp_opcode rejects register-mode ROR
3. DSP_EXTEND16 rd_con/rm_con (rn_con absent, rn may be SP: legal here)

**Tried.**  asm run on ror #4 and #32: rejected. d1.c (sxtb16 ror #8, sxtab16): 8 of 8 lines ran, same (verification 2026-12-10).

**Open.**  nothing else

## `th_uadd8`

- hash: dbeabed78b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Emits UADD8 Rd, Rn, Rm through its table.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  d1.c (uadd8 + sel, GE bits per byte): 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  no SP/PC constraint (DSP_REG3); UNPREDICTABLE only

## `th_usub8`

- hash: 425534f280
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Emits USUB8 Rd, Rn, Rm through its table.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  d1.c (usub8 + sel): 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  no SP/PC constraint (DSP_REG3); UNPREDICTABLE only

## `th_sel`

- hash: caf0ff72c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Emits SEL Rd, Rn, Rm through its table.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  d1.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  no SP/PC constraint (DSP_REG3); UNPREDICTABLE only

## `th_pkhbt`

- hash: e0e5a1a7d5
- status: draft
- report: asm-shift-by-register-encoded-as-immediate.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Emits PKHBT/PKHTB through TH_PKHBT, passing the shift on to pkhbt_emit.

**Needs.**  1. shift is LSL 0..31 or ASR 1..32
2. shift mode is immediate

**Checked by.**  1. type via shape shift_allowed and thumb_pkhbt_opcode; value NOTHING
2. NOTHING (a register shift gives LSL #<reg number> as seen in pkhbt_emit)

**Tried.**  p1.c: 2 of 2 lines ran, same (verification 2026-12-10); 2.: asm-shift-by-register-encoded-as-immediate.md (judge `o0`).

**Open.**  The check belongs in either thumb_pkhbt_opcode or the PKH shape; not decided which.
