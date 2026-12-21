# ssa-iv-strength: counters in SSA: strength reduction

**Status:** open · **Fix complexity:** L · **Depends on:** ssa-rotate, ssa-licm · **Board:** required
**Plan:** [step 4](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 9d1629944e4f2ad3

## Goal

A counter is a phi in the loop's header with one step. What `iv_analysis.c` (1,472 lines) finds becomes a walk over those phis, and
`iv_strength_reduction.c` (1,570) moves onto it. The rules about entries the flat IR cannot see (`tcc_ir_hidden_entry`) go: the CFG has those edges.

## Interface

`int ssa_opt_iv_strength(IRSSAOptCtx *ctx)` in `source/opt/ssa/loop/iv_strength.c`, pass name `ssa:iv_strength_reduction` as now. The analysis in
`source/opt/ssa/loop/iv.c`, for the next two tasks.

## Steps

1. `iv.c`: counters of a loop with start, step, width and signedness, and values derived from one (`i * 4 + base`).
2. The pass on it. The walking pointer is a new phi; its first value goes to the preheader, its step to the latch.
3. Compare object by object, then delete `flat/loop/iv_strength_reduction.c` and the file that wraps it. `flat/loop/iv_analysis.c` still has
   users on flat IR (`const_sim.c`, `loop_unroll.c`, `loop_eliminate.c`, `ptr_iv_exit_subst.c`): it goes with the last of them.

## Done when

- The pass runs in SSA form, `flat/loop/iv_strength_reduction.c` is gone.
- Loops over arrays, structs and rows are no longer than today. Board set: no worse in cycles.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`. `444_iv_ptr_walk_inner_loop.c`, `374_postinc_sum.c`, `375_postinc_copy.c`. Wrapping, narrow and 64-bit
  counters are in `loop_shapes_entry.c` (`uchar_wrap`, `near_max`, `wide`).

## Hidden tests

- Where the pass runs, what is gone, six loops; programs made of loops.

## Not in this task

- Exit tests ([ssa-iv-exits](ssa-iv-exits.md)), unrolling ([ssa-unroll-late](ssa-unroll-late.md)), x86_64's `vectorize`.
