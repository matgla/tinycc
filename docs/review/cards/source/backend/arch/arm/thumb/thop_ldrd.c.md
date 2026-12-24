# source/backend/arch/arm/thumb/thop_ldrd.c

## `ldrd_imm_emit`

- hash: 29294ca770
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the 32-bit LDRD/STRD (immediate) word: P (bit 24), U (23), W (21) from `puw`, Rn, Rt, Rt2 and the
8-bit word offset.

**Needs.**
1. `a->imm` is the offset divided by 4 and fits 8 bits.
2. Registers are 0..15.
3. P=0,W=0 is not passed (that space is LDREX/STREX/TBB).

**Checked by.**
1. th_ldrd_imm / th_strd_imm pass `imm >> 2` after ldrd_args_ok (0..1020, multiple of 4); line 39 masks `& 0xff`.
2. thop_emit_table's register checks (THOP_SHAPE_LDRD).
3. ldrd_args_ok line 51.

**Tried.**  nothing needed (no NOTHING). out/p1.c (negative, zero and 1016-byte offsets of long long loads/stores):
`same`, 11 of 11 lines.

**Open.**  nothing

## `ldrd_args_ok`

- hash: 9f15b0fb60
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Accepts an LDRD/STRD immediate form only for a non-negative word-aligned offset up to 1020, P or W set, and
(for a load) two different registers.

**Needs.**
1. Offset 0..1020, multiple of 4 (the sign goes in U).
2. Not P=0 and W=0.
3. LDRD: Rt != Rt2 (UNPREDICTABLE).
4. Rt, Rt2 not SP/PC; with write-back Rn differs from Rt and Rt2 (UNPREDICTABLE).

**Checked by.**
1. line 49.
2. line 51.
3. line 53.
4. NOTHING here; the C callers use allocator registers (never SP/PC as data) and no write-back form with Rn in the
   pair (not checked for asm input).

**Tried.**  out/p1.c: `same`, 5 of 8 lines (the three rejecting returns 50, 52, 54 never ran: no caller passed a bad
offset).

**Open.**  4 for inline asm `ldrd r0, r1, [r0], #8` was not tried.

## `th_ldrd_imm`

- hash: 0861d0f68f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits LDRD Rt, Rt2, [Rn, #imm] in the addressing mode `puw`, or a size-0 opcode when ldrd_args_ok refuses.

**Needs.**
1. The caller checks for the size-0 result (falls back to two LDRs).

**Checked by.**
1. arm-thumb-emit.c:1140 (`pair.size != 4`), arm-thumb-call.c:4984-4989, arm-thumb-emit.c:2112 (`ot_check`); the asm callers (arm-thumb-asm.c:2707, 2734) go through thumb_emit_opcode, which errors on an invalid opcode (line 228).

**Tried.**  nothing needed (no NOTHING). out/p1.c: `same`, 4 of 5 lines (not 65, the refusal).

**Open.**  nothing

## `th_strd_imm`

- hash: 5755d9b8ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits STRD Rt, Rt2, [Rn, #imm] in the addressing mode `puw`, or a size-0 opcode when ldrd_args_ok refuses.

**Needs.**
1. The caller checks for the size-0 result.

**Checked by.**
1. the same callers as th_ldrd_imm (arm-thumb-emit.c:1140, arm-thumb-call.c:4985, arm-thumb-asm.c:2734).

**Tried.**  nothing needed (no NOTHING). out/p1.c: `same`, 4 of 5 lines (not 73, the refusal).

**Open.**  nothing
