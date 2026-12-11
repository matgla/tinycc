# source/backend/arch/arm/thumb/thop_mem_imm.c

## `th_ldr_imm`

- hash: cf8c0de1c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_LDR_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.

## `th_ldrb_imm`

- hash: 2c507c45a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_LDRB_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.

## `th_ldrh_imm`

- hash: 28de6a604d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_LDRH_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.

## `th_ldrsb_imm`

- hash: 2b6ec95582
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_LDRSB_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.

## `th_ldrsh_imm`

- hash: 263b27a148
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_LDRSH_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.

## `th_str_imm`

- hash: dc74d38d77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_STR_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.

## `th_strb_imm`

- hash: a728519162
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_STRB_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.

## `th_strh_imm`

- hash: 59af94ea86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: forwards its arguments to thop_emit_table with TH_STRH_IMM; the table and its shapes pick and range-check the encoding.

**Needs.**  none beyond the types (range, register and PUW validity are the shapes' and callers' job).

**Checked by.**  n/a; callers (arm-thumb-mem.c post-increment load/store) range-check the offset to 0..255 before calling.

**Tried.**  m1.c (added at verification): loads and stores of every width through a pointer at small, negative and large offsets, plus post-increment walks: same at every level; 2 of 2 lines ran.

**Open.**  nothing in this group.
