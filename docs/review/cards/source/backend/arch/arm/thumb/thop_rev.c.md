# source/backend/arch/arm/thumb/thop_rev.c

## `thop_rev`

- hash: 4e38284d93
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the args (rd, rm, ra=rm) and encodes through thop_emit_table with the given table.

**Needs.**
1. table holds the right opcode bases and shapes (T32 rm duplicated at bit 16)
2. rd/rm are valid register numbers (low for T16)

**Checked by.**
1. thop_rev.c:44,51,58,65 tables; thop_shapes_def.h:987-1016 shape places (rd 8, rm 0, ra 16) match ARM ARM for REV/REV16/REVSH/RBIT
2. thop_emit constraints (REG_LOW_ONLY for T16, REG_NOT_PC for rd); Rm=PC/SP in T32 is not checked (unpredictable anyway; callers pass allocated registers)

**Tried.**  rev1.c (bswap32/64/16 at -O0..-O2) and rev2.c (inline asm rev/rev16/revsh/rbit, stated output): all five functions ran, hosts/stated output agree, verdict same.

**Open.**  Rm=PC/SP in the T32 form is not rejected; unreachable from the compiler's allocator. Not tried through the assembler.

## `th_rev`

- hash: 9c33c7800c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes REV Rd,Rm via TH_REV.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed (trivial wrapper; table in thop_rev.c checked against ARM ARM: BA00/BA40/BAC0, FA90F080/90/B0/A0).

**Tried.**  rev2.c asm path, verdict same.

**Open.**  nothing.

## `th_rev16`

- hash: 0ee944c610
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes REV16 Rd,Rm via TH_REV16.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed (trivial wrapper; table in thop_rev.c checked against ARM ARM: BA00/BA40/BAC0, FA90F080/90/B0/A0).

**Tried.**  rev2.c asm path, verdict same.

**Open.**  nothing.

## `th_revsh`

- hash: 4799ce4401
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes REVSH Rd,Rm via TH_REVSH.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed (trivial wrapper; table in thop_rev.c checked against ARM ARM: BA00/BA40/BAC0, FA90F080/90/B0/A0).

**Tried.**  rev2.c asm path, verdict same.

**Open.**  nothing.

## `th_rbit`

- hash: 76f634f2d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Encodes RBIT Rd,Rm (T32 only; clz_rbit feature gate) via TH_RBIT.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed (trivial wrapper; table in thop_rev.c checked against ARM ARM: BA00/BA40/BAC0, FA90F080/90/B0/A0).

**Tried.**  rev2.c asm path, verdict same.

**Open.**  nothing.
