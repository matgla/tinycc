# ssa-early-unroll: unroll without leaving SSA

**Status:** open · **Fix complexity:** L · **Depends on:** ssa-cfg-edit · **Board:** no
**Plan:** [step 5](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 c519cc1b6d058c1e

## Goal

A loop nest that unrolls is brought into SSA form up to six times at `-O2` (`unroll3` in `test_ssa_ratchet.py`): every level leaves SSA, copies and comes back. After this it is
two for any function, one early form and the late one.

## Steps

1. `ssa:early_unroll` on `ssa_edit_copy_block`; `swap_blocks` and its undo go.
2. What runs between the levels today, `sra`, `dse` and `dead_local_slot_elim`, runs once behind the last level or in SSA form. Measure both.
3. `ssa:loop_const_sim` in SSA form, with the early unroller.

## Done when

- `CONSTRUCTIONS` in `test_ssa_ratchet.py`: at most 2 for each function at each level (today `unroll2` 4, `unroll3` 6 at `-O2`).
- The same loops unroll completely. Code size at `-O2` within 0.1% of today's; every file that grows by more than 100 B explained.
- Compile time at `-O2` goes down.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`. `108`-`110_loop_unroll_*.c`, `308_fuzz_unroll_indexed_store_alias.c`, `522_unroll_zig_loop_tables.c`, `fill` in `loop_shapes_entry.c`.

## Hidden tests

- SSA forms of five nests at every level, no loop left in them at `-O2`; programs made of loops.

## Not in this task

- The budget of the unroller.

## Notes

- `u[i] += t[j]` with `j < i` (a triangle) keeps its loops at `-O2` today.
