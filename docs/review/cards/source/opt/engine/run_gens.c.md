# source/opt/engine/run_gens.c

## `tcc_ir_opt_run_stateful_gens`

- hash: d6aae8cf39
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Runs a stateful pass: builds DU chains if any gen asks for them, calls `ops->begin`, then for every instruction calls `ops->each_pre` and hands each non-NOP instruction to the first gen whose op matches (a wildcard `op < 0` matches all), sums the positive results, calls `ops->end` and clears `ctx->pass_state`.

**Needs.**
1. Each instruction goes to exactly one gen, the first matching one, so a wildcard gen must be last in the table.
2. DU chains exist before a gen that needs them runs.
3. `each_pre` sees every index, NOPs included (block boundaries landing on a NOP).
4. The instruction indices stay valid while the loop runs: no gen inserts or removes instructions before `i` (the bound is re-read, but a shift would skip or revisit an instruction).
5. `ctx->pass_state` is set before the first gen and cleared after `end`; `begin`/`each_pre`/`end` may be NULL.
6. Only positive gen results count as changes.

**Checked by.**
1. run_gens.c:83-90 (`break` after the first match, whatever it returns); the callers' tables: known_bits.c:1890-1908 has its wildcard `kb_dest` last, var_tmp_fwd.c:270-273 has none.
2. run_gens.c:63-71; unreachable today: both callers build their tables with `OPT_GEN_ENTRY_FLAT` (opt_dsl_entry.h:32-33), which sets `needs_du = 0`, so lines 66-67 and 71 never run.
3. run_gens.c:78-79, before the NOP skip at 81-82. Only known_bits has one (`kb_each_pre`, known_bits.c:866); var_tmp_fwd passes NULL (var_tmp_fwd.c:264-268).
4. NOTHING here; the callers' gens insert no instructions (no insert call in known_bits.c or var_tmp_fwd.c).
5. run_gens.c:73, 78, 93-95 (each pointer tested).
6. run_gens.c:86-88.

**Tried.**
4: no program; nothing in the two callers can break it.
out/rg1.c (masks, shifts, a copy chain, a loop, a narrowing) and out/rg2.c (redundant ANDs, shifted masks, copy chains): judge `same`, 24 of 28 lines ran (not 66-67, 71: unreachable, see 2; not 88: no gen returned a change in these programs).

**Open.**  Line 88 (a gen returning a change) never ran; the difference from `tcc_ir_opt_run_gens` (there a gen returning 0 lets the next one try, here the first match owns the instruction) relies on each table's order, reviewed only for the two current callers.

## `opt_dsl_set_src1_imm`

- hash: 54515c4c3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces src1 of quad i with a vreg-less INT32 immediate v of btype bt, via irop_make_imm32 and tcc_ir_set_src1.

**Needs.**  1. The op has a src1 slot (otherwise tcc_ir_set_src1 silently returns).
2. The caller's rewrite is semantically valid for imm v/bt (guard is the caller's).
3. For STORE_INDEXED/POSTINC src1: narrow width kept by tcc_ir_set_src1 (tccir_operand.c:1679).

**Checked by.**  1. tccir_operand.c:1671/1699 (has_srcN, silent no-op). 2. caller (guards in each REWRITE site). 3. tccir_operand.c:1679-1683.

**Tried.**  1 no-op on ops without the slot: wrapper is a faithful forwarder. out/p1.c (verification: constant fold x-x, (a|3)^(a|3), c1&0xf0|c2<<4 via fold.c): 'same', 3 of 3 lines.

**Open.**  Nothing.

## `opt_dsl_set_src2_imm`

- hash: 11eb7c108d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces src2 of quad i with a vreg-less INT32 immediate v of btype bt, via irop_make_imm32 and tcc_ir_set_src2.

**Needs.**  1. The op has a src2 slot (otherwise tcc_ir_set_src2 silently returns).
2. The caller's rewrite is semantically valid for imm v/bt (guard is the caller's).
3. src2 must not carry a barrel-shift annotation (debug tripwire tccir_operand.c:1709 aborts; release builds do not check).

**Checked by.**  1. tccir_operand.c:1671/1699 (has_srcN, silent no-op). 2. caller (guards in each REWRITE site). 3. NOTHING in release; CONFIG_TCC_DEBUG only.

**Tried.**  1 no-op on ops without the slot: wrapper is a faithful forwarder. out/p1.c (verification: unsigned x*8, y/16, x%32 via strength.c sr_mul/sr_udiv/sr_umod): 'same', 3 of 3 lines.

**Open.**  Condition 3 of src2 is left to callers; not probed with a program (no caller produces it that I found in strength.c:63/74, fold.c:269, but barrel-shift interplay not checked).

## `opt_dsl_set_src1_ref`

- hash: 3d8f05efad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards *v by value to tcc_ir_set_src1 for quad i.

**Needs.**  none beyond the types (v non-NULL, valid).

**Checked by.**  none

**Tried.**  out/p1.c (sr_mul) and out/p2.c (narrow_mull_lo): 'same', 3 of 3 lines.

**Open.**  nothing

## `opt_dsl_set_src2_ref`

- hash: 1736efa3a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards *v by value to tcc_ir_set_src2 for quad i.

**Needs.**  none beyond the types (v non-NULL, valid).

**Checked by.**  none

**Tried.**  out/p2.c (verification: the low word of a widening multiply, narrow_mull_lo, narrow.c:319): 'same', 3 of 3 lines.

**Open.**  nothing

## `tcc_ir_opt_run_gens`

- hash: 4678153cee
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Runs a table of pre-SSA generator descriptors `gens[0..count-1]` once in forward IR order over every non-NOP instruction, lazily building `ctx->du` up front if any generator sets `needs_du` and stopping per instruction after the first matching generator returns `d > 0`.

**Needs.**
1. `ctx != NULL`, `ctx->ir != NULL`, `gens != NULL` when `count > 0`, and `0 <= count <= SHRT_MAX` (`short first[]`).
2. Every `gens[g].op` is `< TCCIR_OP_COUNT` (or `< 0` for wildcard) and every `ir->compact_instructions[i].op` is in `[0, TCCIR_OP_COUNT)`.
3. Every generator that reads `ctx->du` sets `gens[g].needs_du != 0`, and callers sharing `ctx` across consecutive `tcc_ir_opt_run_gens` passes invalidate `ctx` before the next pass when the IR changed (`ctx->du_gen == ctx->generation` would otherwise keep stale `du`).
4. A generator returning `d > 0` does not invalidate `ctx->du` facts (def positions, use counts, or `max_tmp` bounds) relied upon by later instructions in the same `tcc_ir_opt_run_gens` pass.
5. A generator returning `d > 0` does not expect a subsequent generator in `gens` to run on instruction `i` in the same pass (even if `i`'s opcode changed), and a generator returning `<= 0` does not mutate `i`'s opcode.

**Checked by.**
1. NOTHING in `run_gens.c`; callers pass static `IROptGen` tables and initialized `IROptCtx`.
2. NOTHING in `run_gens.c`; guaranteed by static `IROptGen` tables (`TccIrOp`) and IR construction.
3. NOTHING in `run_gens.c` (`ctx.c: tcc_ir_opt_ctx_require_du` skips rebuild when `du_gen == generation`, and `run_gens.c` does not call `tcc_ir_opt_ctx_invalidate`); `function_pipeline.c:82-88` calls `tcc_ir_opt_gens_fusion_ex`, `tcc_ir_opt_gens_deref_indexed_ex`, and `tcc_ir_opt_gens_disp_ex` consecutively on the same `pipeline_ctx` without `tcc_ir_opt_ctx_invalidate` in between.
4. NOTHING in `run_gens.c` (`ctx->du` is never invalidated/rebuilt mid-loop; note `gens_fusion.c:755` `deref_indexed_fusion` allocates new temp vregs past `du->max_tmp`, which `du_chains.c:31,41` maps into `PARAM` slots when `max_par > 0`).
5. `run_gens.c:47-50` breaks out of the generator loop on `d > 0` (by design); `d <= 0` relies on generator contract.

**Tried.**
- `out/test_du_collision.c` (27/27 lines of `tcc_ir_opt_run_gens` ran; `deref_indexed_fusion` allocated two new temps colliding with `PARAM 0` in `du`, `same` because `P0` was written via `STORE` so `du->def[PARAM 0] == -1`).
- `out/test_deref_shl_redef_min.c` (`hit` in generator `gen:deref_indexed_fusion`, filed as `flat-deref-indexed-scaled-index-redefined-after-shl.md`).

**Open.**
- Whether any pre-Phase-2 pass can leave a non-`STORE` definition of `PARAM` in `du->def` for a newly allocated temp past `du->max_tmp` to collide with across `tcc_ir_opt_gens_deref_indexed_ex` / `tcc_ir_opt_gens_disp_ex`.
