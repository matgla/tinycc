# ssa-mid-target: target fusions behind SSA

**Status:** open · **Fix complexity:** M · **Depends on:** none · **Board:** no
**Plan:** [step 6](../plans/opt_single_ssa.md)
**Hidden tests:** 6 files, sha256 c3dcce5bced7c003

## Goal

Fused addresses, `select`, 64-bit halves: shapes the machine has, not simplifications. They run between the two forms, so the SSA passes behind them have to know every one. They move behind the last form, unchanged.

## Steps

1. Find which passes of the late stage read a fused form (`ssa:deref_indexed`, `ssa:addr_reassoc`, `target_gens`, and `licm` for `LOAD_INDEXED`). Those move too, or learn the plain form.
2. Move `run_opt_pipeline`, `run_post_pipeline_passes` and the three target shapes of `late_cleanup_group` behind `tcc_ir_opt_run_ssa_pipeline`, one group per commit.
3. `pack64_implicit` and `select` also run at `-O0`: they stay there.

## Done when

- `byte_store_merge`, `inplace_arith`, `global_base_share`, `memmove_to_indexed_stores`, `compact_nops_pre_*` and every `ZZ2_*` marker are not dumped between the forms; `ZZ2_sel` is dumped
  behind the last.
- `a < b ? a : b`, `(x >> 32) + (unsigned)x` and `a[i + 4]` are no longer than today.
- `-O0` objects are identical.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `test_ssa_ratchet.py`, `test_codegen_asm.py`, `test_*_codegen.py`; `make test-golden-ir`.

## Hidden tests

- What runs behind the last form, three short functions; programs made of loops.

## Not in this task

- New fusions.
