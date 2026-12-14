# source/opt/include/opt_range.h

## `ir_range_safe`

- hash: ab0523959e
- status: draft
- report: deref-indexed-load-moves-above-local-write.md, fold-single-bit-test-load-moves-above-local-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when `ir_range_first_hazard` finds no instruction strictly between lo and hi with a hazard in `mask` (and, with IR_HZ_JOIN_END, hi not a jump target); a thin wrapper.

**Needs.**
1. A hazard that moving/reading across the range must respect is represented in `mask`/IR_HZ_ALL: any write that may alias a moved read, including a direct write to an address-taken variable.
2. Every instruction strictly in (lo, hi) is looked at (the loop bounds), and hi < lo is refused.
3. A jump target at hi is reported (JOIN_END), and one in (lo, hi) (JOIN), NOPs included.
4. The consumer at hi (and lo) is not examined: the caller must vet them.
5. lo and hi are valid indices into compact_instructions.
6. The caller passes IR_HZ_ALL minus only classes it has proven harmless (const_local_table passes JOIN|JOIN_END only).

**Checked by.**
1. NOTHING (ir_op_props / instr hazards: DEST_LVAL, DEST_STACKOFF, MEM_WRITE only; a VAR-vreg write is no hazard)
2. range.c:84-91 (loop k in lo+1..hi-1; line 83 hi<lo)
3. range.c:85, 92 (JOIN via mask & ~JOIN_END in loop; JOIN_END at hi), range.c:30-31 (is_jump_target)
4. NOTHING here: callers (deref_indexed.c, fold.c, ptr_store_dse.c, xform.c)
5. NOTHING (no bounds check; callers pass found indices)
6. NOTHING (per-caller)

**Tried.**
1. deref_indexed program from the open report not re-run; fold.c fbt_load_movable: out/single_bit_load_above_local_write.c: hit (new bug, single-bit-load-above-local-write.md).
4, 5, 6: not tried separately.

**Open.**  Callers ptr_store_dse.c:345 and xform.c:40 not tested for the same missing-direct-write hazard (xform.c's ir_xform_same_block users, const_local_table's JOIN-only query not attacked). Only one program-batch run (4 programs in out/sb1.c plus the minimized one).
