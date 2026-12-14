# source/opt/engine/gen_adapters.c

## `tcc_ir_opt_gens_fusion_ex`

- hash: 6e7eaa1f9f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the fusion generator table through tcc_ir_opt_run_gens and returns its change count (trivial forwarder).
**Needs.**  none beyond the types.
**Checked by.**  n/a. Caller function_pipeline.c only calls it at optimize > 0.
**Tried.**  ga1.c, ga2.c (verifier, 2026-12-10): 2 of 2 lines ran, same.
**Open.**  The generators' own soundness lives in the gen files, not here.

## `tcc_ir_opt_gens_deref_indexed_ex`

- hash: 6702594b71
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the deref-indexed fusion generators and returns the change count (trivial forwarder).
**Needs.**  none beyond the types.
**Checked by.**  n/a. Caller gates on opt_indexed_memory.
**Tried.**  ga1.c, ga2.c (verifier, 2026-12-10): 2 of 2 lines ran, same.
**Open.**  nothing.

## `tcc_ir_opt_gens_bool_ex`

- hash: 0dfb9801b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the bool generators and returns the change count (trivial forwarder).
**Needs.**  none beyond the types.
**Checked by.**  n/a. Caller gates on opt_bool_idempotent and invalidates ctx first.
**Tried.**  ga1.c, ga2.c (verifier, 2026-12-10): 2 of 2 lines ran, same.
**Open.**  nothing.

## `tcc_ir_opt_gens_call_result_ex`

- hash: e8ddcb39bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the call-result generators and returns the change count (trivial forwarder).
**Needs.**  none beyond the types.
**Checked by.**  n/a. Callers gate on opt_dead_store and init a fresh ctx.
**Tried.**  ga1.c, ga2.c (verifier, 2026-12-10): 2 of 2 lines ran, same.
**Open.**  nothing.

## `tcc_ir_opt_gens_branch_ex`

- hash: 22ebde9e8e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the branch generators and returns the change count (trivial forwarder).
**Needs.**  none beyond the types.
**Checked by.**  n/a. Caller pipeline_table.c inits a fresh ctx and adds the result to `ch`.
**Tried.**  ga1.c, ga2.c (verifier, 2026-12-10): 2 of 2 lines ran, same.
**Open.**  nothing.
