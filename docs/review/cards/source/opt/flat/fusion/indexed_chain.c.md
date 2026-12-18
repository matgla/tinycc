# source/opt/flat/fusion/indexed_chain.c

## `tcc_ir_opt_gens_chain_ex`

- hash: da046257b9
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated)
- kind: fact

**Says.**  Runs `opt_dsl_dispatch_indexed_chain_flat` across `LOAD_INDEXED` and `STORE_INDEXED` instructions via `OPT_FLAT_SWITCH_WALK` (single-def `base_vr` and `ir_xform_indexed_operands_hold` checked per step).

**Needs.**  none beyond the types

**Checked by.**  `indexed_chain.c:104-107` (trivial 4-line wrapper).

**Tried.**  none (trivial); `2/2` lines ran across tests.

**Open.**  none
