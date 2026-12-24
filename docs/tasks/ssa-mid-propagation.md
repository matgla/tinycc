# ssa-mid-propagation: the propagation group into SSA

**Status:** open · **Fix complexity:** L · **Depends on:** none · **Board:** no
**Plan:** [step 6](../plans/opt_single_ssa.md)
**Hidden tests:** 6 files, sha256 d82f0915cdcdfca1

## Goal

Twelve passes run between the two SSA forms because they need what the first one found (`propagation_group`). Each goes into a pass that already knows the answer in SSA form.
`global_init` is the one that matters (39 KB); start there.

## Steps

1. Switch each pass off with `scripts/pass_ablation.py`. One that costs nothing is deleted, not ported.
2. `global_init`, `symref_prop`, `const_local_table`: a load from a constant object is a value, in `ssa:fold` or `ssa:slot_const`.
3. `known_bits` into `ssa:vrp`. `ptr_local_fwd`, `const_var_prop`, `yf_promote`: what the SSA preparation does already, once more after it.
4. `string_calls`, `mem_inline`, `switch_collapse`, `setif_fuse`, `uninit_ub`: before the first form, or as passes of it.

## Done when

- None of the twelve names, nor `propagation_group`, is dumped between the two forms.
- A word of a `static const` table is its value after unrolling (today only the first one is); `((x << 4) | 3) & 12` is known to be 0.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `test_ssa_ratchet.py`; the programs that `global_init` (59) and `known_bits` (35) change; `test_bit_test_probe_codegen.py`, `test_known_high_word_codegen.py`.

## Hidden tests

- What is left in the middle at every level, the two folds; programs made of loops.

## Not in this task

- `ssa_prep` (it runs before the first form and stays).
