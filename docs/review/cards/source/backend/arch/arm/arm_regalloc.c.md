# source/backend/arch/arm/arm_regalloc.c

## `arm_op_narrow_capable`

- hash: 25b3e13fce
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: returns whether an IR opcode has a 16-bit Thumb encoding needing low registers (`r0`-`r7`), used only to accumulate `narrow_uses` register-preference weights in `regalloc_phi.c`.

**Needs.**  None beyond the types (pure heuristic table lookup; returning 0 or 1 only affects low- vs high-register preference, never correctness).

**Checked by.**  `regalloc_phi.c:1193-1235` (`ra_build_narrow_weights`) and `regalloc_scan.c:2697,2795,2814` (only affects register preference heuristic).

**Tried.**  Nothing beyond reading all callers; 10 of 10 lines ran across `out/p1_load_store_add_imm.c` and others.

**Open.**  Nothing.

## `tcc_gen_machine_regalloc_target`

- hash: 4290e36f26
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: returns `&arm_target`, the ARM Thumb-2 `RegAllocTarget` descriptor.

**Needs.**  None beyond the types.

**Checked by.**  `arm_regalloc.c:95-98`.

**Tried.**  Nothing; 2 of 2 lines ran on every judged program.

**Open.**  Nothing.
