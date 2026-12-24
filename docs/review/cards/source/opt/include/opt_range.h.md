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

## `ir_range_safe_except`

- hash: 858fa4db15
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `ir_range_first_hazard_except(ir, lo, hi, mask, except) < 0`: no instruction strictly between `lo` and `hi` carries a hazard in `mask` (with opcode hazards ignored for ops in `except` while instruction-level hazards still apply), and if `IR_HZ_JOIN_END` is in `mask` and `hi > lo`, `hi` is not a jump target; returns 0 on hazard or inverted range (`hi < lo` when `lo >= 0`).

**Needs.**
1. `ir != NULL` and `0 <= lo < ir->next_instruction_index`, `0 <= hi < ir->next_instruction_index` (if `lo < 0` and `hi < lo`, `range.c:67-68` returns `lo < 0`, making `ir_range_safe_except` return 1).
2. Every `q->op` in `(lo, hi)` is `< TCCIR_OP_COUNT` and `< 128` (since `IROpSet` holds `uint64_t w[2]` in `op_props.h:89`).
3. Callers check `lo` itself when `lo` can carry a hazard, and check `hi` when `hi` can carry non-join hazards or when `hi == lo` (`range.c:69-75` scans `(lo, hi)` only and checks `IR_HZ_JOIN_END` at `hi` only when `hi > lo`).
4. Callers only clear genuinely harmless bits from `IR_HZ_ALL` or place genuinely harmless ops in `except` (all three callers — `xform.c: ir_xform_same_block`, `umaal_fusion.c: umaal_straight`, `cmp_expr_fold.c: cef_memory_stable_between` — carry explicit `IR_LEGACY_GAP_HZ` / `IR_LEGACY_GAP_OPS` exclusions and inverted-range shortcuts).

**Checked by.**
1. NOTHING in `opt_range.h` or `range.c`; relies on valid indices from callers.
2. `tccir.h:286` (`TCCIR_OP_COUNT` < 128) and `op_props.h:89`.
3. Caller-side (`umaal_fusion.c:99` checks `from` with `IR_HZ_FROM_OP`; `range.c:69-75` enforces `(lo, hi)` and `hi > lo`).
4. NOTHING in `ir_range_safe_except`; open caller gap reports exist for `cmp_expr_fold.c` (`IR_HZ_JOIN_END`, `IR_HZ_NONLOCAL`) and `ir_xform_same_block` (`IR_HZ_JOIN`, `IR_HZ_ASM`, `IR_HZ_NONLOCAL`).

**Tried.**
- `out/test_xform_reads_mem.c`, `out/test_du_collision.c`, `out/test_deref_shl_redef_min.c`, `out/test_umaal_asmgoto.c`, `out/test_cef_volatile.c` (2/2 lines ran; `test_deref_shl_redef_min.c` hit via `ir_xform_same_block` -> `ir_gen_deref_indexed_fusion` missing index redefinition check).

**Open.**
- The `IR_LEGACY_GAP_HZ` / `IR_LEGACY_GAP_OPS` exclusions in the three callers (`xform.c`, `umaal_fusion.c`, `cmp_expr_fold.c`).
