# source/ir/regalloc.h

## `ra_int_reg_callee_saved`

- hash: 12301038c5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial table lookup / safe-no predicate: returns 1 iff core register `r` is in the active target's `callee_saved` list.

**Needs.**  None beyond the types.

**Checked by.**  `regalloc.h`: 63-70.

**Tried.**  Ran 6/6 lines in `out/p21_ssa_asm_narrow.c` and `out/p38_ssa_dom_only.c` (both `same`).

**Open.**  Nothing.
