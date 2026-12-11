# source/backend/arch/arm/thumb/thop_mrs.c

## `mrs_emit`

- hash: 4336679058
- status: draft
- report: asm-unknown-special-register.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the 32-bit MRS word from base, Rd<<8 and SYSm (a->rm).

**Needs.**
1. rd <= 15 (and not SP/PC)
2. sysm fits 8 bits and names a real special register

**Checked by.**
1. NOTHING in this function; th_mrs callers: arm-thumb-call.c passes the allocator's rout (a valid GPR); arm-thumb-asm.c passes op.reg unchecked
2. NOTHING here; arm-thumb-call.c takes only 2 hex digits (n == 5) so <= 0xff; asm: thumb_parse_special_register returns 0xff for any unknown name, never rejected

**Tried.**  asm-unknown-special-register.md program a.c (`mrs %0, bogusreg`): accepted silently, o0 hit. Rd = SP/PC in asm not tried.

**Open.**  rd range for asm operands (mrs sp, ...) not run.

## `msr_emit`

- hash: 35a6af5f3e
- status: draft
- report: asm-unknown-special-register.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the 32-bit MSR word from base, Rn<<16, mask<<10 and SYSm.

**Needs.**
1. rn <= 15 (not SP/PC)
2. mask <= 3 (else it spills into bit 12+)
3. sysm fits 8 bits and is a real register

**Checked by.**
1. NOTHING here; call path passes an allocated register, asm path op.reg unchecked
2. thumb_parse_special_register_mask returns 1..3; call path passes constant 2
3. NOTHING (asm: 0xff for unknown names)

**Tried.**  Unknown name in msr is the same defect as the mrs program (shared parser; verifier saw `f380 88ff` in the disassembly). b.c (verifier): valid `msr primask` / `msr apsr_nzcvq` round trip, same, all lines ran.

**Open.**  rn=SP/PC from asm not tried.

## `th_mrs`

- hash: 3e1da9a996
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: encodes MRS rd, sysm through the TH_MRS table.

**Needs.**
none beyond the types

**Checked by.**
trivial

**Tried.**  a.c (o0, asm-unknown-special-register.md), b.c (same, valid primask/apsr reads).

**Open.**  nothing

## `th_msr`

- hash: 5340f327cc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: encodes MSR specreg, rn with mask through the TH_MSR table.

**Needs.**
none beyond the types

**Checked by.**
trivial

**Tried.**  b.c (verifier): `msr primask` and `msr apsr_nzcvq` round trip, same.

**Open.**  nothing
