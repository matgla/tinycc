# ssa-mid-dead-stores: one dead-store pass, in SSA

**Status:** open · **Fix complexity:** L · **Depends on:** ssa-mid-memory · **Board:** no
**Plan:** [step 6](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 a46f98e8576c306c

## Goal

Nineteen entries delete stores nobody reads, each for one shape (`run_dead_store_and_cleanup`, `late_cleanup_group`), and run in a loop of up to four rounds. In SSA form with an alias question they are one pass.

## Steps

1. Switch each pass off with `scripts/pass_ablation.py`. One that costs nothing is deleted, not ported.
2. One backward walk over the blocks for locals, globals and pointers, on what `ssa/dce/` and `ssa:ptr_store_dse` have.
3. Special cases stay special only if the ablation says so: `dead_static_store` (needs the whole file), the VLA passes, `dead_pre_inf`.
4. `byte_store_merge`, `inplace_arith`, `global_base_share` are target shapes: [ssa-mid-target](ssa-mid-target.md).

## Done when

- `escape_copy_call`, `dead_vla_struct`, `alloca_load_fwd`, `zero_vla`, `slot_const_store_fold`, `dse`, `dead_static_store`, `dead_local_slot`, `dead_lea_store`,
  `dead_temp_local`, `dead_pre_inf`, `ZZ_dead_init_via_call` and `ZZ_late_cleanup_1` are not dumped between the forms.
- A field or a global written twice is stored once; a local array that is only passed through leaves no store.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `test_ssa_ratchet.py`; `310_fuzz_dse_longlong_loop_store.c`; `alias_bound`, `vla`, `carry` in `loop_shapes_entry.c`; the open `dead-vla-*` reports in `docs/bugs`: fix one that the new pass covers.

## Hidden tests

- What is left in the middle, stores left in three functions; programs made of loops.

## Not in this task

- Volatile stores and what an `asm goto` label may read: never dead.
