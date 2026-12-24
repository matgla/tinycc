# source/backend/arch/arm/thumb/thop_shift_imm.c

## `thop_shift_imm`

- hash: 9251a4bbce
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial forwarding wrapper from `THOP_SHIFT_IMM_FN` to `thop_emit_table` for immediate shift instructions.

**Needs.**
1. None beyond the types.

**Checked by.**
1. `thop_shift_imm.c:45-47` (`th_shift_imm_normalize` and `shift.value & 0x1f`).

**Tried.**  None needed (trivial).

**Open.**  Nothing.
