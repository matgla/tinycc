# ssa-iv-exits: exit tests of loops in SSA

**Status:** open · **Fix complexity:** M · **Depends on:** ssa-iv-strength · **Board:** no
**Plan:** [step 4](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 a22f71246580c0bd

## Goal

Four small passes about when a loop ends and what a counter is afterwards leave the flat IR: `ssa:loop_guard_elim`, `ssa:bounds_iv`, `ssa:first_iter_exit`,
`ssa:ptr_iv_exit_subst`.

## Steps

1. **Look before porting.** Switched off, `ssa:bounds_iv` and `ssa:ptr_iv_exit_subst` change no program of `tests/ir_tests`, and `test_sanitize.py` and
   `345_ptr_iv_exit_subst.c` pass without them (`2026-12-21`). Confirm it with `scripts/pass_ablation.py` over the corpus, with `-fsanitize=bounds` too. If it holds,
   delete them.
2. `ssa:first_iter_exit` changes one test program (`344_first_iter_exit.c`). Port it only if it is small on `iv.c`.
3. `ssa:loop_guard_elim` on dominance: a guard that a dominating test already decided.

## Done when

- No pass of these four runs on flat IR; `flat/loop/bounds_iv.c` and `flat/loop/seq_guard_elim.c` are gone.
- `ssa:loop_guard_elim` runs in SSA form under that name; `ssa:first_iter_exit` does too, or is deleted.
- A check of `-fsanitize=bounds` that the loop proves costs no instruction.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`. `402_seq_loop_guard_elim.c`, `344`, `345`, `797`, `992`, `test_sanitize.py`. Two rows of `FIRES`.

## Hidden tests

- Where the passes run, what is gone, the proven check; programs made of loops.

## Not in this task

- `ssa:vrp`, which decides the same checks from the range of the counter.
