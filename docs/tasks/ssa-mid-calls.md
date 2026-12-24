# ssa-mid-calls: calls and symbol addresses before SSA

**Status:** open · **Fix complexity:** M · **Depends on:** none · **Board:** no
**Plan:** [step 6](../plans/opt_single_ssa.md)
**Hidden tests:** 6 files, sha256 c28fbfb590d70052

## Goal

`const_call_replace` and `ssa:switch_call_replace` replace a call by what it returns, `symaddr_cse` shares the address of a symbol. The first two run before the first SSA form, where
their results are folded at once; the third is a value like any other and belongs to `ssa:gvn`.

## Steps

1. Switch each pass off with `scripts/pass_ablation.py`. One that costs nothing is deleted, not ported.
2. Move the two call passes in front of `run_ssa_prep_passes`. They read what the callee's summary says, so check functions compiled again at the end of the file.
3. `ssa:gvn` numbers symbol addresses. The analyses of the whole file look for direct symbol operands: read the note about `symaddr_cse_late` in `function_pipeline.c`.

## Done when

- The three names are not between the two SSA forms; `const_call_replace` is dumped before the first `ssa_rename`.
- `tcc_ir_opt_symaddr_cse` is gone.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `test_ssa_ratchet.py`; `103_pure_func_multiple.c`; the 49 programs `ssa:switch_call_replace` changes and the 90 of `symaddr_cse` (`TCC_DISABLE_PASS`).

## Hidden tests

- Where the three run, that the function is gone; programs made of loops.

## Not in this task

- Purity analysis itself.
