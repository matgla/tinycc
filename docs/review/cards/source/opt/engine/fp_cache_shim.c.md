# source/opt/engine/fp_cache_shim.c

## `tcc_ir_opt_fp_cache_init`

- hash: f9932548b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  `tcc_opt_fp_mat_cache_init(ir)`: allocates the offset cache; forwarder.

**Needs.**  1. none beyond the types (function.c guards the call with opt_fp_offset_cache; the cache's own lookup/record are guarded by the same flag).

**Checked by.**  trivial forwarder, shim.c:25.

**Tried.**  ran in a.c, b.c, c.c, e.c (judge same / hit elsewhere).

**Open.**  The group is trivial; the logic is in fp_mat_cache.c. Only the single-pass program was judged.

## `tcc_ir_opt_fp_cache_clear`

- hash: 7327ccecd2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_opt_fp_mat_cache_clear, which marks every entry invalid.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial). Callers codegen.c:4791, 7358, 7705 clear at function/pass start; clearing is always safe.

**Tried.**  out/b.c, out/c.c ran all 3 lines (same).

**Open.**  Not called at joins/labels: that is the open report.

## `tcc_ir_opt_fp_cache_free`

- hash: 2d9e79bf2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to `tcc_opt_fp_mat_cache_free`: frees the entries array and the cache.

**Needs.**  1. none beyond the types (callee tests null; sets pointer NULL).

**Checked by.**  trivial forwarder, shim.c:35.

**Tried.**  ran in a.c, b.c, c.c, d_noopt.c (judge same).

**Open.**  The group is trivial; the logic is in fp_mat_cache.c. Only the single-pass program was judged.

## `tcc_ir_opt_fp_cache_lookup`

- hash: 50c424cdc9
- status: draft
- report: fp-offset-cache-stale-register-after-join.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_opt_fp_mat_cache_lookup; returns 1 and the register if a valid entry holds the frame offset.

**Needs.**  none beyond the types (a hit is only right if the register still holds fp+offset: the caller's job)

**Checked by.**  the shim itself is trivial. The staleness condition is NOTHING: arm-thumb-emit.c:2348 uses a hit without checking the register was written or control joined since record; nothing calls invalidate_reg.

**Tried.**  out/a.c (-ffp-offset-cache): hit at -O1/-O2/-Os = fp-offset-cache-stale-register-after-join.md; out/b.c (default flags) ran it, same.

**Open.**  invalidate_reg has no caller outside the shim; that is the cause in the report. Other writers of a cached register (calls, spills) not explored.

## `tcc_ir_opt_fp_cache_record`

- hash: 7d93ab9846
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_opt_fp_mat_cache_record, which stores offset->register.

**Needs.**  none beyond the types

**Checked by.**  trivial. Callers arm-thumb-emit.c:2374, 2400 record only callee-saved dest_reg.

**Tried.**  out/b.c ran all 3 lines (same); out/a.c records the entry the hit reuses.

**Open.**  nothing

## `tcc_ir_opt_fp_cache_invalidate_reg`

- hash: 9f90a14397
- status: draft
- report: fp-offset-cache-stale-register-after-join.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to tcc_opt_fp_mat_cache_invalidate_reg, which drops entries using phys_reg.

**Needs.**  none beyond the types

**Checked by.**  trivial and correct; but grep finds no caller in source/ except the declaration (opt.h:372), so the invalidation never happens.

**Tried.**  no program can run it: it has no caller (out/a.c, b.c, c.c: did not run).

**Open.**  nothing beyond the report

