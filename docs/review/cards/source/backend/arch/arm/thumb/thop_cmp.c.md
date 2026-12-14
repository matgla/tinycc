# source/backend/arch/arm/thumb/thop_cmp.c

## `cmp_reg_t2_custom_emit`

- hash: 9f9e9fef50
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the 16-bit CMP Rn,Rm (encoding T2, 0x4500): Rn bit 3 goes to bit 7, Rn[2:0] to bits 2:0, Rm (4 bits) to bits 6:3.

**Needs.**
1. rn and rm are 0..15 (rm << 3 would spill into bit 7 otherwise).
2. rn is not PC, rm is not PC (T2 is UNPREDICTABLE for PC).
3. Not both registers low (UNPREDICTABLE; T1 should be chosen).
4. No shift, flags not BLOCK, not in an IT block (T2 CMP sets flags).

**Checked by.**
1. NOTHING in this function. thumb.c: thop_emit_in checks rn via REG_NOT_PC and rm via REG_ANY (thop_reg_ok); the 4-bit range depends on thop_reg_ok.
2. rn: REG_NOT_PC in thop_shapes_def.h:433. rm: NOTHING (REG_ANY lets PC through).
3. Variant order in TH_CMP_REG (thop_cmp.c:96): T1 comes first and takes the low/low case; with enc=16BIT and both low, T1 still wins. No explicit test.
4. thumb.c thop_emit_in: shift != NONE skips T16 variants without shift fields; BLOCK and in_it_block skip implicit_s variants.

**Tried.**  out/ssp1.c (verifier, 2026-12-10: `-fstack-protector-strong` epilogue `cmp r3, ip`, int and long long compares): `same`, 4 of 4 lines. For 2, a PC operand is not produced by the compiler's register allocator; only inline asm could reach it.

**Open.**  Rm=PC is accepted. Not tested with a program.

## `thop_cmp_imm`

- hash: 60238bcf77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: packs rn, imm, flags and enc into thop_args (rd = 0xf) and emits from the table.

**Needs.**  none beyond the types.

**Checked by.**  none needed; thop_emit_in does the checks.

**Tried.**  out/ssp1.c: `same`, all lines ran.

**Open.**  nothing.

## `thop_cmp_reg`

- hash: f553a261b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: packs rn, rm, flags, shift and enc into thop_args (rd = 0xf) and emits from the table.

**Needs.**  none beyond the types.

**Checked by.**  none needed; thop_emit_in does the checks. Unlike thop_cmp_imm it sets no .imm; that is fine, no CMP register shape reads it.

**Tried.**  out/ssp1.c: `same`, all lines ran.

**Open.**  nothing.

## `th_cmp_reg`

- hash: 9519b0f701
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial: ignores rd and emits CMP rn, rm from TH_CMP_REG (T1, then T2, then T3 with shift).

**Needs.**  none beyond the types; (void)rd is intended, since CMP has no destination.

**Checked by.**  none needed. The open report asm-teq-register-form-rejected.md concerns the TEQ register form, not this function.

**Tried.**  out/ssp1.c: `same`, all lines ran.

**Open.**  Caller arm-thumb-emit.c dispatch at 2690 passes rd through unused; not examined further.
