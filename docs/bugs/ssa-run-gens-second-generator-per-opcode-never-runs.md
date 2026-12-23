# ssa_opt_run_gens calls only the first generator of each opcode, so `arm_mul_to_shl` and `arm_mla_accum_add_imm` never run

**Status:** closed (fixed 2026-12-23: `ssa_opt_run_gens` now loops over all generators matching `op` starting from `first[op]` until one returns `> 0`) · **Severity:** missed optimisation (dead code) · **Found:** 2026-12-03 (while adding `TCC_DISABLE_PASS=gen:NAME`) · **Reported by:** claude-opus-5-5

## Summary
`source/opt/ssa/engine/driver.c: ssa_opt_run_gens` keeps `first[op]`, the lowest table index for each opcode, and calls
`gens[first[op]].fn` only, whether it changed anything or not. Its comment says "Every instruction asked every pattern for
its opcode", which is what the flat `tcc_ir_opt_run_gens` does (it tries the next generator when one returns 0). The SSA
loop has broken after the first match since #10 (b9b1be1ad0); fcc853234e kept that.

The only SSA table with two generators for one opcode is the ARM target table (`source/backend/arch/arm/ssa_opt_arm.c`,
`ssa_gen_arm[]`, lines 1469-1479):
- `TCCIR_OP_MUL`: `arm_mla_fusion` runs, `arm_mul_to_shl` (`ssa_gen_arm_reduce_mul_to_shift`, line 501) never does;
- `TCCIR_OP_MLA`: `arm_mla_zero_product` runs, `arm_mla_accum_add_imm` (`ssa_gen_arm_fuse_mla_accum_through_add_imm`, line 972) never does.

Nothing else calls the two functions, so they are untested code that the review list counts as live.

## Reproducer
Read the loop (driver.c, `ssa_opt_run_gens`). There is no wrong output: `x * 8` is already `SHL #3` before the SSA
passes, so `arm_mul_to_shl` may cover nothing the others miss. Whether either generator would still fire is open.

## Root cause
Missing loop: after `gens[first[op]].fn` returns 0, the next generator with the same opcode is not asked.

## Regression lock
none

## Likely fix
Loop from `first[op]` over the generators of that opcode until one returns > 0, as `tcc_ir_opt_run_gens` does. The two
generators then run for the first time: run `make test-ir` and the MiBench size/speed numbers before keeping them, and review
them (they have never executed), or delete them if the other passes already cover their shapes.

**Fix complexity:** S (the loop) + review of two never-run generators
