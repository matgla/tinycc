# source/ir/gen/state.c

## `tcc_ir_free`

- hash: 59fa53cf28
- status: draft
- report: objsize-vreg-facts-survive-ir-free.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Releases a function's IR state and everything it owns; afterwards nothing may still refer to it.

**Needs.**
1. Every heap block owned by a `TCCIRState` field is released, also when a compile error skipped the pass that frees it.
2. No block is released twice, and no borrowed block is released.
3. Nothing that outlives the state points into it.
4. No cache or fact keyed on the state's address survives it (the next `tcc_ir_alloc` may reuse the address).
5. The caller clears `tcc_state->ir`.

**Checked by.**
1. state.c:166-398 and the callees, except `capi_calls`: NOTHING here (freed only by lifetime.c: tcc_ir_flow_checks and capi_check.c: tcc_ir_capi_check).
2. state.c: freed fields are NULLed or the struct dies at 400; callees seen NULL what they free.
3. NOTHING in this function; not audited beyond the switch-function snapshot having its own free.
4. NOTHING for `objsize_fact_ir` (fold_math.c): broken, see report. `nrvo_cache` is bracketed by sret_nrvo.c: nrvo_cache_end; irexec.c resets `X.vscir` at line 3183 (enclosing function not read).
5. function.c:795, 954, 1883, 2025; frontend/gen/core/state.c:520.

**Tried.**
1. `capi_calls`: not run; by reading, a leak on an abandoned function body under -Wyasc-c-api, no output effect.
3. Nothing run.
4. out/a.c, out/c1.c: o0 (bug). out/b.c, out/d.c: same (vreg numbers presumably did not line up). out/ctl.c: same (control).

**Open.**  `ignored_vregs` is never freed, but ssa.c:1268 says it is never written (grep found only a read in vreg.c).
Condition 3 and the longjmp behaviour of `nrvo_cache` were not attacked. The string-length half of the objsize table
was not tried. The pointer-field comparison was by grep, so a field with an unusual declaration could be missed.

## `tcc_ir_init_interval_starts`

- hash: a4af9acbab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets start, incoming_reg0/1 and allocation r0/r1/offset of the first `count` intervals to the "not started / no register" values.

**Needs.**
1. `intervals` has at least `count` elements.
2. All other fields are already in their wanted initial state (zero).

**Checked by.**
1. The three callers in tcc_ir_clear_live_intervals pass the same constant used in the tcc_mallocz size (state.c:58-59, 74-75, 84-85).
2. tcc_mallocz always memsets (libtcc.c: tcc_mallocz).

**Tried.**  out/st1.c (verifier, 2026-12-10): same, 9 of 9 lines ran (every compiled function allocates an IR state).

**Open.**  nothing

## `tcc_ir_clear_live_intervals`

- hash: b26bb6c251
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees and reallocates the variable, temporary and parameter interval tables at their initial sizes, initialises them, frees remat_imm and hoisted_addr and resets the next_* counters.

**Needs.**
1. Every pointer freed is NULL or heap-owned by `ir` and not used afterwards.
2. Each size field matches the new allocation.
3. Counters are reset consistently with the tables.
4. Allocation does not fail unnoticed.

**Checked by.**
1. Only caller is tcc_ir_alloc (state.c:122) on a fresh tcc_mallocz'd state, so all pointers are NULL; the NULL guards and tcc_free(NULL) keep a later reuse safe.
2. Size fields set right before each allocation (lines 53, 62, 78) with the same constants.
3. Lines 60, 76, 86.
4. NOTHING: tcc_mallocz results are not null-checked here; tcc_malloc is assumed to abort on failure (not inspected).

**Tried.**  Read only; no program can reach a different path since the single caller runs on a zeroed state. out/st1.c (verifier): same, 24 of 27 lines ran (not 56, 65, 81: the NULL-guarded frees, never taken on a zeroed state).

**Open.**  Whether tcc_malloc aborts on OOM. Fields of TCCIRState outside these (e.g. other interval-related counters) are left to tcc_ir_alloc's zeroing.

## `tcc_ir_reset`

- hash: df8a18b388
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Does nothing (stub with a TODO).

**Needs.**  none beyond the types.

**Checked by.**  Nothing calls it (grep over source/: only the declaration in ir/core.h:33 and the definition).

**Tried.**  nothing

**Open.**  If it is ever called expecting a reset, it silently leaves the state untouched. No program can run it: it has no caller (st1.c: "did not run: tcc_ir_reset").

## `tcc_ir_alloc`

- hash: 6cbad3ffe5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates and initializes a zeroed `TCCIRState` with initial instruction, live-interval, operand-pool, linear-scan, and stack-layout buffers.

**Needs.**
1. Allocation failures (`block` or `compact_instructions`) must not return a partially initialized `TCCIRState`.
2. Non-zero initial state invariants (`leaffunc = 1`, `basic_block_start = 1`, `INTERVAL_NOT_STARTED`, `incoming_reg* = -1`, `PREG_NONE`) must hold at function entry.

**Checked by.**
1. `state.c:92-96, 130-134` (`exit(1)` on NULL); `tcc_mallocz` zeroes all remaining fields (`state.c:91`).
2. `state.c:110, 112, 122` (`tcc_ir_clear_live_intervals` -> `tcc_ir_init_interval_starts` at `state.c:38-49`), `state.c:125, 136` (`tcc_ir_pools_init`, `tcc_ls_initialize`).

**Tried.**  Covered by every judged program (40 of 44 lines ran; unreached lines `94-95, 132-133` are OOM `exit(1)` handlers).

**Open.**  none
