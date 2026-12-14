# source/backend/arch/arm/thumb/thop_mul.c

## `mul_t16_emit`

- hash: cdd58d55f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes T16 MULS: Rdm in bits 0-2, Rn in bits 3-5, size 2.

**Needs.**  1. rd and rm are low registers (masked with &7, so a high register would silently alias).
2. rd is also the second source (T16 form).

**Checked by.**  1. thop_mul.c: th_mul line 76 (all <= 7).
2. thop_mul.c: th_mul lines 78-81.

**Tried.**  m1/m2 did not reach it; m3.c (C code, -O levels) and m4.c (inline asm `muls r0, r1, r0`) ran all 3 lines: same (verification, claude-opus-5-5).

**Open.**  The & 7 masks hide a wrong caller; nothing else calls the table.

## `long_mul_emit`

- hash: 62ff117574
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Packs RdHi, Ra(RdLo), Rn, Rm into a 4-byte T32 long-multiply word.

**Needs.**  1. All four registers are <= 15 (no masking).
2. rdhi != rdlo, and neither is PC/SP (architecture constraint, not encoded).

**Checked by.**  1. NOTHING in this function; callers in arm-thumb-alu.c pass allocated hw registers (tcc_gen_machine_umull_mop).
2. NOTHING here; callers allocate the two dest registers separately (mach_get_dest_reg with excl).

**Tried.**  m1.c (64-bit mul, umull+mla path): same on all levels.

**Open.**  Whether a register >15 or rdlo==rdhi can come from the asm front end (th_umull via arm-thumb-asm.c) was not tried.

## `th_mul`

- hash: 85727a2110
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Chooses MULS T16 when all registers are low, rd equals one source and flags may be clobbered; otherwise MUL T32.

**Needs.**  1. T16 only if flags may be set (flags != BLOCK).
2. For T16, rd == rm or rd == rn, and the other source is passed as Rn.
3. ENFORCE_ENCODING_16BIT is not honoured when rd differs from both sources (falls to T32).

**Checked by.**  1. thop_mul.c line 77 (BLOCK excluded); caller guarantee: arm-thumb-gen.c: flags_safe returns BLOCK when codegen_flags_live.
2. lines 78-81.
3. NOTHING (a forced 16-bit request silently gets 32-bit).

**Tried.**  m1.c, m2.c: same, lines 80-81 not run. m3.c reached the T16 path from C codegen (6 of 6 lines), m4.c from inline asm `muls`: same (verification). Live-flags case (compare, multiply, branch) did not break.

**Open.**  Whether codegen_flags_live is set correctly is outside this group.

## `th_mla`

- hash: fe08ae2319
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: emits MLA Rd = Ra +/- Rn*Rm via the table.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m1.c ran th_mla only.

**Open.**  nothing

## `th_mls`

- hash: fdf9442939
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: emits MLS Rd = Ra +/- Rn*Rm via the table.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m4.c (inline asm `mls`): same. C `c - a*b` (m3.c msub) is not emitted as MLS (verification).

**Open.**  nothing

## `th_umull`

- hash: 1d282fa0d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: maps (rdlo, rdhi, rn, rm) to args rd=rdhi, ra=rdlo for UMULL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m1.c, m3.c (u64 = a*b): same; the mapping rd=rdhi, ra=rdlo matches long_mul_emit.

**Open.**  nothing

## `th_umlal`

- hash: caa67342fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: maps (rdlo, rdhi, rn, rm) to args rd=rdhi, ra=rdlo for UMLAL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m3.c (u64 acc += a*b) and m4.c (asm umlal): same (verification); the mapping rd=rdhi, ra=rdlo matches long_mul_emit.

**Open.**  nothing

## `th_umaal`

- hash: f02cfc2d63
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: maps (rdlo, rdhi, rn, rm) to args rd=rdhi, ra=rdlo for UMAAL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m3.c (a*b + c + d, u64) and m4.c (asm umaal): same (verification); the mapping rd=rdhi, ra=rdlo matches long_mul_emit.

**Open.**  nothing

## `th_smull`

- hash: 2a4792f36d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: maps (rdlo, rdhi, rn, rm) to args rd=rdhi, ra=rdlo for SMULL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m3.c ((long long)a*b) and m4.c (asm smull): same (verification); the mapping rd=rdhi, ra=rdlo matches long_mul_emit.

**Open.**  nothing

## `th_smlal`

- hash: 4120ebc8ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: maps (rdlo, rdhi, rn, rm) to args rd=rdhi, ra=rdlo for SMLAL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m3.c (acc + (long long)a*b) and m4.c (asm smlal): same (verification); the mapping rd=rdhi, ra=rdlo matches long_mul_emit.

**Open.**  nothing

## `th_udiv`

- hash: d0b35fa9e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: emits UDIV via the table.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m3.c (unsigned / and %) and m4.c (asm udiv): same (verification).

**Open.**  nothing

## `th_sdiv`

- hash: af83b0fd2c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: emits SDIV via the table.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  m3.c (int / and %) and m4.c (asm sdiv): same (verification).

**Open.**  nothing
