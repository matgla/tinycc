# source/backend/arch/arm/thumb/thop_shift_reg.c

## `shift_reg_t1_emit`

- hash: 9d8364d8b0
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Encodes the 16-bit T1 register-controlled shift (`LSLS`/`LSRS`/`ASRS <Rdn>, <Rm>`) as `base | (a->rm << 3) | (a->rd & 0x7)` with size 2.

**Needs.**
1. `a->rd <= 7`, `a->rm <= 7`, and `a->rd == a->rn`.
2. Not emitted inside an IT block (`!a->in_it_block`) and caller does not forbid setting flags (`a->flags != FLAGS_BEHAVIOUR_BLOCK`).
3. `base` is a valid T16 register-shift base (`0x4080` LSL, `0x40C0` LSR, `0x4100` ASR) and target supports T16.

**Checked by.**
1. `thumb.c:669,679,690` (`thop_emit_in` checks `rd_con = REG_LOW_ONLY | REG_EQ_RN` and `rm_con = REG_LOW_ONLY` from `THOP_SHAPE_T16_SHIFT_REG` in `thop_shapes_def.h:1051-1060`).
2. `thumb.c:706,716` (`thop_emit_in` checks `implicit_s = true` against `FLAGS_BEHAVIOUR_BLOCK` and `a.in_it_block`).
3. `thop_shift_reg.c:62,65,68` (`TH_LSL_REG`, `TH_LSR_REG`, `TH_ASR_REG` tables) and `thumb.c:652` (`feat = {.t16 = 1}`).

**Tried.**  `out/shift_t1.c` (`same`, 3 of 3 lines ran; tests `<<=`, `>>=` signed/unsigned, and live flags across a shift).

**Open.**  Nothing.

## `thop_shift_reg`

- hash: 18d2a4f7ca
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial wrapper forwarding `(rd, rn, rm, flags, enc)` to `thop_emit_table(table, ...)` (with `in_it_block = 0`).

**Needs.**  None beyond the types and that callers do not invoke `th_{lsl,lsr,asr,ror}_reg` inside an IT block.

**Checked by.**  Callers in `arm-thumb-alu.c:887-966,1671-1686` and `arm-thumb-emit.c:2692-2697` are never inside an IT block (inline asm shifts go through `thumb_data_shift_opcode` -> `th_mov_reg`, `arm-thumb-asm.c:4311`).

**Tried.**  `out/shift_t1.c` (`same`, 2 of 2 lines ran).

**Open.**  Nothing.
