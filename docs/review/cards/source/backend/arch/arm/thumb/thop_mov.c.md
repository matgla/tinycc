# source/backend/arch/arm/thumb/thop_mov.c

## `mov_reg_t1_shift_emit`

- hash: 4a6b38c6f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 16-bit LSL/LSR/ASR Rd,Rm,#imm5 encoding, or size 0 when it does not apply.

**Needs.**
1. rd, rm < 8
2. shift is LSL/LSR/ASR/NONE (not ROR/RRX)
3. flags: S set outside IT, or not S inside IT
4. shift value already normalized: <=31, or 32 for LSR/ASR (imm5=0)
5. shift mode is immediate

**Checked by.**  1: line 36. 2: line 36. 3: line 37. 4: th_mov_reg: th_shift_imm_normalize (thop_mov.c:60); `&0x1f` at line 43 maps 32 to 0 correctly. 5: th_mov_reg line 57 diverts register shifts.

**Tried.**  a1.c (judge: same): IT-block lsl/lsr/asr, lsl #31, asr #32 via inline asm, all correct.

**Open.**  LSL #0 inside an IT block (no flags) emits the MOVS T2 form, which the ARM ARM calls UNPREDICTABLE in an IT block; not tested on hardware. Reached only from inline asm.

## `th_mov_reg`

- hash: a73aee7d74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Routes a MOV with a register shift to th_mov_reg_shift, normalizes an immediate shift, then emits through TH_MOV_REG.

**Needs.**
1. register-mode shift goes to the register-shift encoder
2. immediate shift is normalized or rejected
3. in_it matches the real IT state

**Checked by.**  1: line 57. 2: line 60. 3: caller (arm-thumb-asm.c in_it_block).

**Tried.**  a1.c ran 5 of 6 lines; only the reject path (line 61) did not run.

**Open.**  Open reports on asm shifts (shift-by-register, shift-by-zero) concern the asm caller, not this function.

## `mov_imm_t1_emit`

- hash: 4290852d46
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns MOVS Rd,#imm8 (T1) for low rd, imm<=255, flags not BLOCK, else size 0.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `th_mov_imm`

- hash: 6c57a7b9b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to the MOV immediate table.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `th_movt`

- hash: 39873913ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to the MOVT table.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `mov_reg_shift_t1_emit`

- hash: 510dcfa4c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 16-bit LSLS/LSRS/ASRS/RORS Rd,Rs register-shift encoding when rd==rm, or size 0.

**Needs.**
1. rd==rm, both low, rs low
2. type is not RRX and not NONE (th_shift_type_to_op ICEs on NONE)
3. T1 sets flags outside an IT block and not inside: flags behaviour must match (BLOCK outside IT must not use it)
4. enc not 32BIT

**Checked by.**  1: line 104. 2: RRX at line 104; NONE excluded by th_mov_reg line 57 (only caller). 3: NOTHING in this function (no flags/in_it test; th_mov_reg_shift has no in_it parameter). 4: line 104.

**Tried.**  3: the only caller of the register-shift path is inline asm, which forces 32BIT for the S variant inside IT and for non-S outside IT (arm-thumb-asm.c ~3850), so the mismatch is not reachable; a1.c ran it in IT, correct.

**Open.**  Condition 3 is left to the asm caller; a new caller passing BLOCK flags would get flag-setting code.

## `th_mov_reg_shift`

- hash: 2608a825ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to the MOV register-shift table.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `th_movw`

- hash: 7d6c5e9428
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial table-driven wrapper calling `thop_emit_table(&TH_MOVW, ...)` to emit a 32-bit `MOVW Rd, #imm16` (used for `:lower16:` relocations).

**Needs.** None beyond the types.

**Checked by.** `thop_mov.c:108`.

**Tried.** Exercised in `out/t21_movw_and_lda_stl.c` (`same`, 2/2 lines).

**Open.** Nothing.
