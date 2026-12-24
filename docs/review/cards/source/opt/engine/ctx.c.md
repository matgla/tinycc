# source/opt/engine/ctx.c

## `tcc_ir_opt_ctx_init`

- hash: 2969f920bb
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Initializes an `IROptCtx` struct by setting `generation` to 1, clearing all cached analysis pointers, and resetting the IR's feature-generation counters.

**Needs.**
1. `ir` is a valid `TCCIRState` pointer (dereferenced at L21, L35–36).

**Checked by.**
1. `pipeline_run.c: tcc_ir_opt_run_pipeline` and `pipeline_table.c: pipeline_apply_flat_phase` pass a valid `ir` obtained from the compilation state.

**Tried.** (no gap)

**Open.** nothing.

## `tcc_ir_opt_ctx_free`

- hash: 229516a99d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Frees all cached analysis data held by the context (DU chains, merge bitmap, block-start bitmap, loop structures) and resets the IR's feature-generation counters.

**Needs.**
1. `ctx->ir` is a valid pointer (dereferenced at L41–42).

**Checked by.**
1. `pipeline_run.c: tcc_ir_opt_run_pipeline` and `pipeline_table.c: pipeline_apply_flat_phase` pass a context previously initialized by `tcc_ir_opt_ctx_init` with a valid `ir`.

**Tried.** (no gap)

**Open.** nothing.

## `tcc_ir_opt_ctx_invalidate`

- hash: 1adc4936fb
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Bumps the context generation counter, refreshes the instruction count from the IR state, frees cached DU chains, and frees the frame-pointer analysis.

**Needs.**
1. `ctx->ir` is a valid pointer (dereferenced at L64, L73).

**Checked by.**
1. `pipeline_run.c: pipeline_apply_invalidations` and `pipeline_run.c: tcc_ir_opt_run_group` pass a context initialized by `tcc_ir_opt_ctx_init`.

**Tried.** (no gap)

**Open.** nothing.

## `tcc_ir_opt_ctx_require_du`

- hash: a3638ec6da
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns the cached def-use chain structure by delegating to `tcc_ir_opt_ctx_require_du_mode` with whatever mode is currently stored in `ctx->du_mode`.

**Needs.**
1. `ctx->du_mode` equals `IR_DU_MODE_FULL` at the time `require_du` is called (callers of `require_du` expect full def-use chains, but the function passes the cached mode rather than forcing full).

**Checked by.**
1. NOTHING

**Tried.** 10 programs reached `require_du` (L78 ran in every `same` verdict) and none produced a prior `require_du_mode(ctx, IR_DU_MODE_TMP_ONLY)` call in the same generation, so the stale-mode path (L83–85) was never exercised. No hit was attributed to this function.

**Open.** The mode-stale path was not exercised: no program triggered a temporary-only DU consumer followed by a full-DU consumer without an intervening invalidation.

## `tcc_ir_opt_ctx_require_du_mode`

- hash: 28e887f6b8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns the def-use chain structure for the requested mode, rebuilding it if the cached generation is stale or the requested mode differs from the currently cached mode.

**Needs.**
1. `ctx->ir` is a valid pointer (passed to `ir_opt_du_build_mode` at L86).
2. `ctx->generation` correctly reflects whether the IR has changed since the last build (compared at L83).

**Checked by.**
1. `pipeline_run.c: pipeline_ensure_requirements` passes a context initialized by `tcc_ir_opt_ctx_init`.
2. `pipeline_run.c: pipeline_apply_invalidations` bumps `ctx->generation` after mutation.

**Tried.** (no gap)

**Open.** nothing.

## `tcc_ir_opt_ctx_require_merge`

- hash: f83c71b1ca
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns the merge-point bitmap for the IR, rebuilding it if the cached generation is stale.

**Needs.**
1. `ctx->ir` is a valid pointer (passed to `ir_opt_build_merge_bitmap` at L98).
2. `ctx->generation` correctly reflects staleness (compared at L95).
3. `ctx->n` equals the current instruction count (passed to the builder at L98).

**Checked by.**
1. `pipeline_run.c: pipeline_ensure_requirements` passes a valid context.
2. `pipeline_run.c: pipeline_apply_invalidations` bumps generation after mutation.
3. `pipeline_run.c: pipeline_apply_invalidations` refreshes `ctx->n` from `ir->next_instruction_index`.

**Tried.** (no gap)

**Open.** The function was never reached by any program because no pass in the tested pipeline advertised `IR_PASS_REQUIRES_MERGE`.

## `tcc_ir_opt_ctx_require_block_starts`

- hash: 92e411c77e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns the block-start bitmap for the IR, rebuilding it if the cached generation is stale.

**Needs.**
1. `ctx->ir` is a valid pointer (passed to `ir_opt_build_block_starts_bitmap` at L109).
2. `ctx->generation` correctly reflects staleness (compared at L106).
3. `ctx->n` equals the current instruction count (passed to the builder at L109).

**Checked by.**
1. `pipeline_run.c: pipeline_ensure_requirements` passes a valid context.
2. `pipeline_run.c: pipeline_apply_invalidations` bumps generation after mutation.
3. `pipeline_run.c: pipeline_apply_invalidations` refreshes `ctx->n` from `ir->next_instruction_index`.

**Tried.** (no gap)

**Open.** The function was never reached by any program because no pass in the tested pipeline advertised `IR_PASS_REQUIRES_BLOCKS`.

## `tcc_ir_opt_ctx_require_loops`

- hash: 8445d5b258
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-08
- kind: fact

**Says.** Returns the loop-detection result for the IR, rebuilding it if the cached generation is stale.

**Needs.**
1. `ctx->ir` is a valid pointer (passed to `tcc_ir_detect_loops` at L120).
2. `ctx->generation` correctly reflects staleness (compared at L117).

**Checked by.**
1. `pipeline_run.c: pipeline_ensure_requirements` passes a valid context.
2. `pipeline_run.c: pipeline_apply_invalidations` bumps generation after mutation.

**Tried.** (no gap)

**Open.** The function was never reached by any program because no pass in the tested pipeline advertised `IR_PASS_REQUIRES_LOOPS`.
