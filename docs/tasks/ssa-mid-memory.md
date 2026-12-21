# ssa-mid-memory: memory forwarding into SSA

**Status:** open · **Fix complexity:** M · **Depends on:** none · **Board:** no
**Plan:** [step 6](../plans/opt_single_ssa.md)
**Hidden tests:** 6 files, sha256 629d243491afe69a

## Goal

Six passes forward a store to a load or a copy to its source on flat IR (`run_store_load_fwd_passes`). `ssa:load_cse` and `ssa:slot_const` do the same on SSA form, with dominance instead of a scan.

## Steps

1. Switch each pass off with `scripts/pass_ablation.py`. One that costs nothing is deleted, not ported.
2. For each that is left: the case the SSA pass misses, as a test, then the SSA pass learns it.
3. `invariant_global_load_hoist` belongs to [ssa-licm](ssa-licm.md) when that is done.

## Done when

- `ZZ_csfwd`, `ZZ_padrof`, `ZZ_ladrof`, `ZZ_gslfwd`, `ZZ_iglh` are not dumped between the forms; `tcc_ir_opt_global_sl_fwd`, `tcc_ir_opt_copy_source_load_fwd` and
  `tcc_ir_opt_invariant_global_load_hoist` are gone.
- `G = x * 3; return G + 1;` loads nothing.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `test_ssa_ratchet.py`; `303_fuzz_pslfwd_indexed_read_alias.c`, `global_bound`, `alias_bound` and `escaped_counter` in `loop_shapes_entry.c`.

## Hidden tests

- What is left in the middle, what is gone, the forwarded global; programs made of loops.

## Not in this task

- Dead stores ([ssa-mid-dead-stores](ssa-mid-dead-stores.md)).
