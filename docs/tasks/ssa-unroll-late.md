# ssa-unroll-late: reroll and the partial unroller in SSA

**Status:** open · **Fix complexity:** M · **Depends on:** ssa-iv-strength · **Board:** no
**Plan:** [step 4](../plans/opt_single_ssa.md)
**Hidden tests:** 6 files, sha256 181015464d610042

## Goal

`ssa:reroll` and `ssa:loop_unroll_partial` (`-funroll-loops` only) work on SSA form, the second on `ssa_edit_copy_block`. With them the last loop pass leaves the flat IR,
except `ssa:loop_const_sim` ([ssa-early-unroll](ssa-early-unroll.md)).

## Steps

1. `ssa:reroll` changes two test programs at `-O2` (`350_reroll_ssa.c`, `707_reroll_entry_through_init.c`). Measure first; delete it if the corpus does not need it.
2. The partial unroller: copies of the body appended, phis repaired, the rest loop behind them.

## Done when

- `ssa:loop_unroll_partial` runs in SSA form; `ssa:reroll` does too, or is deleted. `flat/loop/reroll.c` is gone.
- `960_loop_unroll_partial.c`, `963_unroll_countdown.c`, `964_unroll_pointer_walk.c` pass and the first still changes with the pass off.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`. The five programs named above.

## Hidden tests

- Where they run with `-funroll-loops`, what is gone, three loops; programs made of loops.

## Not in this task

- New heuristics for when to unroll.
