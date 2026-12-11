# source/backend/arch/arm/thumb/thop_branch.c

## `bl_t1_emit`

- hash: 825ceada67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes BL T1 (32-bit, 0xF000D000 pattern) from a byte offset, or size 0 when out of range or odd.

**Needs.**  1. imm is an even byte offset in [-2^24, 2^24-2].
2. S=bit24, J1=NOT(I1 xor S), J2=NOT(I2 xor S) per the ARM ARM; fixed bits 11110/11x1 = 0xd000.

**Checked by.**  1: line 37 (the range/odd test). Field split lines 40-46 matches the spec: I1/I2 are bits 23/22, imm10 bits 21:12, imm11 bits 11:1; 0xd000 sets bits 15,14,12 as BL requires.

**Tried.**  br1.c, br2.c (calls, -minline-atomics CAS loops, a function longer than the 16-bit branch reach): 13 of 14 lines ran (not 38, the size-0 return), same at -O0..-Os (verification 2026-12-10).

**Open.**  Callers: size 0 handled by thop_emit/ot_check, not looked at. th_bl_t1(-4) in arm-thumb-emit.c:1772 relies on a relocation to fill the real offset.

## `b_t3_emit`

- hash: 6b652d817e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes conditional B.W (T3) from cond in a->rd and a HALFWORD offset in a->imm (S=bit19, J2=18, J1=17, imm6=16:11, imm11=10:0).

**Needs.**  1. a->imm is a halfword offset fitting 20 signed bits (no check; high bits just dropped).
2. a->rd (cond) < 14 (no check; cond>15 corrupts the opcode, 14/15 are not B<cond>).
3. Callers use halfword units, unlike b_t4/bl_t1 (bytes).

**Checked by.**  1: NOTHING in this function. Callers pass 0 (arm-thumb-call.c:3966,3979) and patch later, asm path passes jump_addr>>1 (arm-thumb-asm.c:4005,4032) after a range test at the call site (not read in full).
2: NOTHING; callers pass TOK condition codes.
3: convention only.

**Tried.**  Read; field layout lines 64-72 matches the ARM ARM T3 encoding. br1.c (conditional branches over a body of ~1 KB) and br2.c: 12 of 12 lines ran, same at -O0..-Os (verification 2026-12-10).

**Open.**  Whether asm line 4005/4032 range-checks the 20-bit halfword offset; a too-far conditional asm branch might silently wrap. Not run.

## `b_t4_emit`

- hash: e294a44d6d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes unconditional B.W (T4, 0xF000 9000 pattern) from a byte offset, or size 0 when out of range or odd.

**Needs.**  1. imm is an even byte offset in [-2^24, 2^24-2].
2. S=bit24, J1=NOT(I1 xor S), J2=NOT(I2 xor S) per the ARM ARM; fixed bits 10x1 = 0x9000.

**Checked by.**  1: line 79. Fields identical to bl_t1_emit except 0x9000 (bit 14 clear, bit 12 set) which is correct for B T4.

**Tried.**  br1.c, br2.c: 13 of 14 lines ran (not 80, the size-0 return), same at -O0..-Os (verification 2026-12-10).

**Open.**  th_b_t4(2) in arm-thumb-emit.c:2527 relies on size!=0; patching of the target not looked at.

## `b_t2_emit`

- hash: 969268618d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes 16-bit B T2 from a byte offset a->imm: base | ((imm>>1)&0x7ff), or size 0 when odd or outside +-2048 bytes.

**Needs.**  1. imm even.
2. imm>>1 in [-1024,1023].
3. base is 0xe000.

**Checked by.**  1,2: line 102 (arithmetic shift, so negative offsets are range-tested correctly). 3: TH_TABLE(TH_B_T2) line 93-ish.

**Tried.**  br1.c, br2.c: 5 of 6 lines ran (not 106, the size-0 return), same at -O0..-Os (verification 2026-12-10). Caller th_b_t2(off) in arm-thumb-call.c:2931 only checks off<-2048 and not the upper side, but off there is backward.

**Open.**  Whether a size 0 result from the ot_check caller is diagnosed (not read).

## `cbz_emit`

- hash: 484c00584b
- status: draft
- report: asm-cbz-forward-label-addend-dropped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes CBZ/CBNZ (T16) from a forward byte offset 0..126 and a low register, or size 0.

**Needs.**  1. val is an even byte offset in 0..126.
2. rd <= 7.
3. The i bit (opcode bit 9) is bit 6 of the byte offset, imm5 (bits 7:3) is bits 5:1.

**Checked by.**  1,2: line 116.
3: NOTHING. Line 118 takes i = (val>>5)&1, which is bit 5 of the byte offset (a duplicate of imm5's top bit); the spec offset is i:imm5:'0', so i must be (val>>6)&1. The linker patch in arm-link.c R_ARM_THM_JUMP6 shifts x>>1 first and so differs from this function.

**Tried.**  Latent: every in-tree caller passes 0 (asm, th_cbz(...,0,..) with a relocation) or skip = store.size+retry.size (arm-thumb-call.c:2941), at most ~8 bytes, so offsets >= 32 are never reached and no compiled program shows it. br2.c (CAS with expected 0 under -minline-atomics, `if (!x)` tests): 7 of 8 lines ran with offset 0 or a small skip, same at -O0..-Os (verification 2026-12-10); no hit/o0, so no NAME.md. Line 118 is confirmed wrong by reading (latent).

**Open.**  Fix would be line 118 -> (val >> 6) & 1. Any future caller with offset >= 32 miscompiles (branches to the wrong place).

## `th_bx_reg`

- hash: 27fece91f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits BX rm via TH_BX.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  br1.c, br2.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `th_bl_t1`

- hash: bff9177c37
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits BL with byte offset imm via TH_BL_T1.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  br1.c, br2.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `th_b_t1`

- hash: 0271694098
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits 16-bit conditional B; imm is masked to 8 bits, so an offset beyond 8 bits wraps silently (halfword units).

**Needs.**  1. imm fits 8 bits as a signed halfword offset; 2. cond < 14.

**Checked by.**  1,2: NOTHING; imm & 0xff truncates. Callers pass small computed halfword counts (arm-thumb-call.c:945,2955,2990 from off>>1) after their own range work.

**Tried.**  br1.c, br2.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  Whether off>>1 at those callers always fits 8 bits signed.

## `th_b_t3`

- hash: e51d69e390
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits B<cond>.W via TH_B_T3 (halfword offset).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  br1.c, br2.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `th_b_t4`

- hash: fb84b4fa23
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits B.W via TH_B_T4 (byte offset).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  br1.c, br2.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `th_b_t2`

- hash: 4edd70643c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits 16-bit B via TH_B_T2 (byte offset).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  br1.c, br2.c: 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `th_blx_reg`

- hash: 03b4931a16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits BLX rm via TH_BLX_REG.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  br1.c (a call through a function pointer): 2 of 2 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `th_cbz`

- hash: 7d0246d353
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Selects CBNZ if nonzero else CBZ and emits it via the table.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  br2.c: 4 of 4 lines ran (cbz and cbnz), same (verification 2026-12-10).

**Open.**  nothing
