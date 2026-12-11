# source/backend/arch/arm/thumb/thop_bitfield.c

## `th_ssat`

- hash: 94a1af1594
- status: draft
- report: asm-ssat-usat-operand-range-unchecked.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Encodes SSAT Rd, #imm, Rn{, shift} as a T32 opcode via TH_SSAT (imm-1 into the 5-bit field).

**Needs.**
1. 1 <= imm <= 32 (else imm-1 does not fit the 5-bit field).
2. Shift: LSL 0..31 or ASR 1..31; value fits imm3:imm2 and ASR #0 is not emitted (it is SSAT16).
3. rn is not SP/PC; rd not PC.
4. rd/rn placed in the right fields, sh bit chosen by shift type.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING for rn (thop_shapes_def.h:197-243 set only rd_con)
4. thop_shapes_def.h:197-243 (shape places + two variants)

**Tried.**
1. ssat #0, #33, #-1, usat #32 via inline asm: wrapped (out/b_imm0.c, c_imm33.c, d_usat32.c).
2. asr #0/#32 gave ssat16; lsl #32 -> lsl #0; lsl #40 -> lsl #8. out/e_asr0.c: `asr #0` (GNU as takes it as plain ssat) runs as ssat16, prints 327683 instead of 127 at -O0 and -O1 (judge o0; Opus verification).
3. ssat r0,#8,sp and ssat r0,#8,pc accepted (GNU as rejects both; Opus verification).
4. ssat #8 asr #2 gave correct result (out/a_ok.c).

**Open.**  Only caller is the inline-asm path; no compiler-generated use. rd=pc not tried; th_usat/th_ssat16 only viewed.

## `th_usat`

- hash: 6028808aff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Builds the T32 USAT word (LSL or ASR variant by shift type) with the saturation bit position in imm2 [4:0], Rd, Rn and the shift amount.

**Needs.**
1. imm is 0..31 (written value used as is, unlike ssat's imm-1).
2. Shift amount is 0..31 for LSL and 1..31 for ASR (ASR #0 is the USAT16 encoding); other shift types are rejected.
3. Rn and Rd are not PC (and not SP on v8-M).
4. The right variant is chosen: LSL/none gets sh=0, ASR gets sh=1.
5. imm2 field is placed without overlap with the shift fields.

**Checked by.**
1. NOTHING (thumb.c thop_place masks; #32 becomes #0, #-1 becomes #31; arm-thumb-asm.c 3372 no check)
2. NOTHING for range (lsl #32 -> lsl #0, asr #0/#32 -> usat16); ror is rejected by shift_allowed (thop_shapes_def.h:223-246)
3. Rd=PC only rejected (rd_con REG_NOT_PC); Rn=PC/SP and Rd=SP: NOTHING
4. thop_bitfield.c:46 table order, shift_allowed masks in thop_shapes_def.h
5. thop_shapes_def.h:223-246 (bits 0-4, 6-7, 12-14 disjoint)

**Tried.**
1. out/u2.c, u5.c: usat #32 and #-1 assembled without error to #0 and #31 -> usat-range-unchecked.md
2. out/u3.c, u4.c, u6.c: lsl #32/#33, asr #0/#32 silently mis-encoded -> same report
3. out/u6.c: usat r0,#4,pc and sp forms accepted -> same report
4./5. out/u1.c (valid #0,#5,#7,#8,#16,#31 with lsl/asr, stated output): all correct; its judge verdict is `o0` only because the stated `1` for `p(0x7fffffff)` (usat #31, asr #31 = 0) is wrong, tcc's 0 is right.
2. (Opus) out/u7.c, valid `usat %0, #4, %1, asr #0` (GNU as: plain usat): judged `o0`, tcc emits usat16 (327683 vs 15) -> usat-range-unchecked.md (same cause as thop_bitfield__th_ssat/ssat-operand-range-unchecked.md).

**Open.** Only reached through inline/standalone asm; the invalid inputs u2-u6 are `rejected` by the hosts (ARM asm), so only u1 and u7 have verdicts. Whether v8-M assemblers should reject SP is by the ARM ARM, not by a host check. th_ssat not reviewed beyond the shared range gap.
