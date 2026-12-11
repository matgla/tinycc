# source/ir/gen/vla.c

## `tcc_ir_gen_vla_alloc`

- hash: cba01619af
- status: draft
- report: vla-aligned-attribute-ignored.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Emits VLA_ALLOC(size, align) with align as a constant int operand.

**Needs.**  1. align is the true required alignment of the object.
2. size is a valid, already-evaluated operand.

**Checked by.**  1. NOTHING in this function; callers pass the type alignment or 8 (alloc.c, fp.c). The `aligned` attribute is lost: vla-aligned-attribute-ignored.md.
2. callers copy vtop (alloc.c: vla alloc path, fp.c: alloca).

**Tried.**  NOTHING for 1 beyond the open report. a.c: VLAs and __builtin_alloca in loops, continue/break, goto, switch: same at all levels.

**Open.**  nothing.

## `tcc_ir_gen_vla_sp_save`

- hash: 406a548758
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Emits VLA_SP_SAVE storing SP to the frame slot `slot`.

**Needs.**  none beyond the types (slot is a valid frame offset allocated by the caller).

**Checked by.**  caller allocates loc -= PTR_SIZE (alloc.c, fp.c).

**Tried.**  Trivial; covered by a.c (same).

**Open.**  nothing.

## `tcc_ir_gen_vla_sp_restore`

- hash: e086d5a2fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Emits VLA_SP_RESTORE loading SP from the frame slot `slot`.

**Needs.**  none beyond the types (slot was written by a prior SP_SAVE on every path).

**Checked by.**  block.c: caller passes the scope slot.

**Tried.**  Trivial; goto-out-of-scope and loop continue/break in a.c: same.

**Open.**  nothing.
