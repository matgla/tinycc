# source/opt/ssa/dce/dce_common.c

## `dce_instr_reads_volatile`

- hash: 63d3edcc00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the instruction accesses volatile memory or names a volatile VAR/PARAM as src1 or src2.

**Needs.**
1. Every volatile memory access in `q` is flagged by tcc_ir_instr_access_is_volatile.
2. Every volatile variable named as a source is found by tcc_ir_operand_names_volatile_var.

**Checked by.**
1. volatile_access.c: tcc_ir_instr_access_is_volatile (line 20). It returns 0 early when `func_has_volatile_access` is clear, so it relies on that flag being set.
2. Lines 22-25, but only src1 and src2. A volatile variable in the dest operand is not tested here. That is fine for a store through a pointer, and the lval check in the first call covers it.

**Tried.**  p1.c and p2.c (in out/): volatile-valued stores overwritten by later stores to globals, locals and arrays. Both judged "same" and neither ran this function, so they prove nothing. out/p3.c (added by the verifier: global, global member, global array element and local-array overwrites, one fed by a volatile load) ran lines 18-20 and 26 (the "not volatile" answer, stores removed), judged "same"; the "volatile" returns (21-25) were not reached, since the volatile load is a separate instruction from the store it feeds. No bug found by reading.

**Open.**  Whether `func_has_volatile_access` is set in every function that has a volatile variable. Not confirmed.

## `sl_temp_has_live_uses`

- hash: 5eb7555188
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the temp has a PHI use or a use in a non-NOP instruction, or if it has no vinfo. Returns 0 only when all its uses are NOPs.

**Needs.**
1. An unknown or out-of-range vreg is treated as live.
2. The use list is complete and current, and uses NOPed by earlier rewrites are really dead.

**Checked by.**
1. Lines 32-33: a missing vinfo returns 1.
2. NOTHING in this function. It relies on the use-def info being kept up to date by its callers.

**Tried.**  p1.c and p2.c ran lines 31-42 except 33 and 37 (the missing-vinfo return and the PHI use). Judged "same".

**Open.**  Stale use lists after rewrites in the same pass.

## `sl_store_byte_width`

- hash: 97e73f1b2b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a btype to its store width in bytes. Returns 0 for any other type, which callers treat as unmodelled.

**Needs.**  none beyond the types.

**Checked by.**  The default case returns 0, and the callers shown in code.md (dead_global_stores.c) reject 0.

**Tried.**  Nothing beyond p1.c and p2.c (INT32 only).

**Open.**  nothing
