# ssa-licm: move invariants out of loops in SSA

**Status:** open · **Fix complexity:** L · **Depends on:** ssa-rotate · **Board:** required
**Plan:** [step 3](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 ed6a535e94a8ee08

## Goal

`source/opt/ssa/loop/licm.c` replaces `flat/loop/licm.c` (3,243 lines) with its three passes. In SSA "invariant" is one look at where the operand is
defined, and a hoisted value is appended to the preheader.

## Interface

`int ssa_opt_licm(IRSSAOptCtx *ctx)`, pass name `ssa:licm`, in SSA form. `ssa:licm_global_load` and `ssa:licm_field_ptr` are parts of it, not passes.

## Steps

1. Computation: operands defined outside the loop, result with one definition, no trap (a division only if the loop runs it on each trip).
2. Loads: no store or call in the loop that may write the place, and either the loop runs the load on its first trip anyway or the address cannot fault.
3. The register limits of the flat pass. Hoisting too much is what cost `mibench_sha` its registers: `ra:parked_split`'s tests must pass.
4. Compare object by object, then delete the flat file.

## Done when

- The three old passes are off the flat list, `flat/loop/licm.c` is gone.
- No load runs before the first exit test of a loop that may make no trips. An aliasing store keeps the load in the loop.
- `mibench_sha` and the board set in cycles: no worse.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`.
- `test_licm_field_ptr_codegen.py`, `test_licm_promoted.py`, `1001_licm_global_load_signedness.c`, `1057_licm_field_ptr_scaled_load.c`, `404_licm_escaped_dest.c`,
  `443_licm_invariant_slot_read.c`, `466_licm_global_load_alias.c`. `guarded_load`, `guarded_div` in `loop_shapes_entry.c`.

## Hidden tests

- Where the pass runs; loads above the guard, loads kept by an aliasing store, loads in five loops; programs made of loops.

## Not in this task

- `ra:licm`, which runs after register allocation.
