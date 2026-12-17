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
