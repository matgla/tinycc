# source/backend/arch/arm/thumb/thop_block.c

## `th_push`

- hash: 795e27ebac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Encodes PUSH of a register list (LR optional, PC dropped), turning a lone high register into STR Rt,[SP,#-4]!.

**Needs.**
1. regs (after stripping LR/PC) is non-empty or LR is set, else an empty PUSH is emitted
2. PC is never meant to be pushed (bit silently dropped)
3. a lone R8-R12 uses the 32-bit STR form, because PUSH.W with one register is unpredictable

**Checked by.**
1. arm-thumb-call.c: callers guard with `if (saved)` (line 993); scratch/emit callers pass one register
2. NOTHING (push {pc} is dropped silently; only reachable from asm)
3. line 63

**Tried.**  out/p1.c, out/blk2.c (judge run by the verifier, 2026-12-10, through `python3 scripts/review_pipeline.py`): `same`, 5 of 6 lines (not 64, the lone-high-register STR form).

**Open.**  Asm `push {pc}` or `push {}` gives an empty or different push; not reachable from C.

## `th_pop`

- hash: 45263ce50b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Encodes POP of a register list, turning a lone high register or LR into LDR Rt,[SP],#4.

**Needs.**
1. regs not empty, else an empty POP is emitted
2. PC goes to the table's imm flag; PC with a lone register is T1 (fine)
3. a lone R8-R12 or LR uses the 32-bit LDR, since POP.W with one register is unpredictable

**Checked by.**
1. arm-thumb-call.c: callers guard (line 1027 `if (saved)`); scratch pops pass one register
2. lines 71-72, 78
3. line 75

**Tried.**  out/p1.c, out/blk2.c: `same`, 5 of 6 lines (not 76, the lone-high-register LDR form).

**Open.**  `ldm sp!, {}` in asm gives an empty pop; not reachable from C. th_ldm truncates its uint32_t regset to uint16_t, harmless (no registers above bit 15).

## `th_ldm`

- hash: 6677140f82
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Encodes LDM Rn{!}, regset, choosing 16- or 32-bit form, mapping SP! to POP, rejecting write-back with the base in the list.

**Needs.**
1. write-back plus base in list is invalid
2. T1 16-bit has implicit write-back iff base not in list; a mismatch needs the 32-bit form
3. regset has at least two registers (LDM.W with one is unpredictable)
4. PC and SP are not in the list improperly (unpredictable)

**Checked by.**
1. line 89
2. lines 93-98
3. NOTHING in th_ldm; C callers use sets of 2-4 (arm-thumb-call.c:216 `word_count >= 3`, 4641 `ndata >= 2`); asm callers unchecked
4. NOTHING in th_ldm; C callers keep SP/PC out (call.c:211 comment); asm unchecked

**Tried.**  out/p1.c (struct copies by value): `same`, 8 of 11 lines (not 86, 90, 96: the SP!, rejected and 16-bit-only branches).

**Open.**  Asm `ldm r0, {r1}` yields LDM.W with one register (unpredictable); asm-only.

## `th_stm`

- hash: 9162599aaf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Encodes STM Rn{!}, regset, 16-bit only with write-back, and 16-bit with the base in the list only when it is the lowest register.

**Needs.**
1. no write-back means 32-bit form (T1 always writes back)
2. write-back with base in list: only 16-bit and only when base is the lowest register
3. regset has at least two registers
4. PC/SP not in the list

**Checked by.**
1. lines 105-111
2. lines 112-119
3. NOTHING in th_stm; C callers use sets of 2-4
4. NOTHING in th_stm; asm unchecked

**Tried.**  out/blk2.c (`stm r0, {r2, r3, r12}` in asm): `same`, 6 of 11 lines (not 109, 112, 117-119).

**Open.**  Same single-register asm case as th_ldm.

## `th_ldmdb`

- hash: 83dcd22ff4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial: emits LDMDB through the table.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  out/blk2.c (`ldmdb %1, {r2, r3}` in asm): `same`, 2 of 2 lines.

**Open.**  Asm callers do not check an empty or single-register list, same as th_ldm/th_stm.

## `th_stmdb`

- hash: cb0ea664b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial: emits STMDB through the table; encoding is ignored.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  out/blk2.c (`stmdb %0, {r2, r3}` in asm): `same`, 2 of 2 lines.

**Open.**  Asm callers do not check an empty or single-register list, same as th_ldm/th_stm.
