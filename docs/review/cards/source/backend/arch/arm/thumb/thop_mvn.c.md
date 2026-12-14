# source/backend/arch/arm/thumb/thop_mvn.c

## `thop_mvn_reg`

- hash: 7a16307bcf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards its arguments to the MVN register table (T1 16-bit or T3 32-bit).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `th_mvn_reg`

- hash: 20da72c618
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Public wrapper over thop_mvn_reg.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `mvn_imm_emit`

- hash: 04d4b0dac1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes MVN Rd,#imm (T3, always 32-bit) with the S bit from flags, or returns size 0 when imm is not a Thumb modified immediate.

**Needs.**  1. a->imm is the value to be complemented already (ENC of ~const), a modified-immediate constant.
2. th_pack_const returns 0 only for imm==0 or for non-encodable constants.
3. packed has bit 26 (i) and bits 14:12, 7:0 only, so it does not clobber rd (bits 11:8) or S (bit 20).
4. rd is a low or high register number < 16, not PC/SP restrictions beyond what caller gives.

**Checked by.**  1. arm-thumb-emit.c: th_generic_mov_imm passes ~imm for imm<0.
2. line 53 (packed==0 && imm!=0 returns size 0); th_pack_const in thumb.c.
3. th_pack_const builds only those bit positions.
4. NOTHING (rd is not masked; callers pass allocated registers).

**Tried.**  Judged a.c: many negative constants (0xFF00FF00 patterns, rotated, INT_MIN, -129 etc.) at every level: same, 6 of 6 lines ran. Not tried: rd >= 16.

**Open.**  The encoding ignores a->enc: an ENFORCE_ENCODING_16BIT request still yields a 32-bit MVN (asm path); not explored.

## `th_mvn_imm`

- hash: cc9596488c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the MVN-immediate opcode through the table; rm is ignored and enc is passed on but unused.

**Needs.**  1. imm is the already complemented constant; 2. flags is the S-bit request.

**Checked by.**  1. th_generic_mov_imm in arm-thumb-emit.c passes ~imm; asm path passes the written immediate.
2. mvn_imm_emit line 51.

**Tried.**  a.c as above: same.

**Open.**  The unused rm and enc; asm `mvn r0, #imm` with a rm operand not examined.
