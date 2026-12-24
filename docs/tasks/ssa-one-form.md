# ssa-one-form: drop the second SSA construction

**Status:** open · **Fix complexity:** L · **Depends on:** ssa-rotate-rest, ssa-iv-exits, ssa-unroll-late, ssa-early-unroll, ssa-mid-calls, ssa-mid-propagation, ssa-mid-memory, ssa-mid-dead-stores, ssa-mid-target, ssa-mid-aggregates · **Board:** required
**Plan:** [step 7](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 d83be81a0291714c

## Goal

`run_early_ssa_stage` hands its `cfg` and `ssa` to the late stage. A function is brought into SSA form once and out of it once, and the two schedules (`SM_EARLY`, `SM_MAIN`) become one.

## Steps

1. Nothing runs between the forms any more (`FLAT_MIDDLE` is empty): remove the deconstruction and the construction between them.
2. One schedule. A pass that ran in both runs where it paid; measure with `pass_ablation.py`.
3. The fallback in `regalloc_entry.c` that builds SSA itself stays for `-O0` with inline `asm` and for debugging.
4. Functions with a computed goto or an `asm goto`: join, or keep a path of their own for good. Measure, decide, write it down.

## Done when

- `ssa_rename` is dumped once per function at `-O1`, `-O2` and `-Os`. `flat/loop/iv_analysis.c` has no user left and is gone.
- Compile time at `-O2` is lower than before [ssa-cfg-edit](ssa-cfg-edit.md) started, size and cycles no worse.
- Peak memory of the native `tcc` within 5% of the baseline of `ssa-cfg-edit`.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`. `CONSTRUCTIONS` becomes 1 everywhere and `FLAT_MIDDLE` empty.

## Hidden tests

- SSA forms of eight kinds of functions at every level, length of eleven loops; programs made of loops.

## Not in this task

- Lifetimes longer than one function.
