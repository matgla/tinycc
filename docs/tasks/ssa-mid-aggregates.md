# ssa-mid-aggregates: aggregates before SSA or in it

**Status:** open · **Fix complexity:** L · **Depends on:** ssa-early-unroll, ssa-mid-memory, ssa-mid-dead-stores · **Board:** no
**Plan:** [step 6](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 78cee2b97c4e73b6

## Goal

`sra` (3,309 lines), `sret_nrvo` (2,555) and `param_home_fwd` run right before the second form, because the flat passes before them expose aggregates. When those are gone the three can run before the only form that is left.

## Steps

1. Tried and lost in Phase 2.1: moving `sra` alone ahead made code larger. Repeat the measurement now that nothing flat runs behind the first form.
2. `sret_nrvo` before `sra`, both before the first form; what unrolling exposes later (`t[i]` with a constant `i`) in SSA form, by `ssa:slot_const`.
3. `ssa:mem_init` and the block initialisers (`block_copy_init`, `small_memset_to_store`, `small_global_memset_to_store`) with them.

## Done when

- `sra`, `sret_nrvo`, `param_home_fwd`, `block_copy_init`, `small_memset_to_store`, `small_global_memset_to_store`, `ssa:mem_init` are not dumped between the forms.
- A struct returned by value is written in place, without a copy.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `test_ssa_ratchet.py`; `1026_block_copy_init_jump_target.c`, `carry` in `loop_shapes_entry.c`; the programs that `sra` (177), `sret_nrvo` (40) and `param_home_fwd` (19) change.

## Hidden tests

- What is left in the middle, a returned struct; programs made of loops.

## Not in this task

- The ABI of structs.

## Notes

- Not asked for, but look at it: `struct V { int x, y; }` whose fields are updated in a loop stays on the stack at `-O2` today.
