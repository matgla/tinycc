# source/ir/regalloc_priv.h

## `ra_trace_on`

- hash: 74f612aa12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if TCC_RA_TRACE_FUNC names the function being compiled, else 0 (debug trace gate only).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  out/a.c, out/b.c ran lines 78-80 (want == NULL: return 0), same; 81-85 need TCC_RA_TRACE_FUNC, which the judge does not set.

**Open.**  nothing

## `ra_vidx_init`

- hash: 7255786be8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Fills the dense VAR/TEMP/PARAM base/count table and a size of at least 1.

**Needs.**  1. nvar, ntemp, nparam >= 0 and every vreg position used is below its count.
2. Type indexes (VAR/TEMP/PARAM) are 1..3 so base[]/cnt[] (4 entries) cover them; type 0 has cnt 0.

**Checked by.**  1. callers regalloc.c: ra_build_intervals and regalloc_scan.c pass ir->next_* counters, which only grow.
2. TCCIR_VREG_TYPE_* constants (tccir_operand.h).

**Tried.**  out/a.c (same) ran it; out/b.c also ran line 108 (size 0 -> 1; likely empty(), which has no vregs), same.

**Open.**  nothing

## `ra_vidx`

- hash: 909b4cafad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps an encoded vreg to its dense table index, or to `size` when it is negative, of type 0 or >PARAM (incl. NEG=7), or past its count.

**Needs.**  1. vr < 0 is rejected before the unsigned type decode.
2. Type 0 and types above PARAM give no table slot (cnt[0]=0; t > PARAM test).
3. Position check p >= cnt[t] bounds the index.
4. Callers test idx < size before indexing.

**Checked by.**  1. line 113.
2. line 117 and ra_vidx_init line 102.
3. line 117 (p is masked, non-negative).
4. regalloc.c:1082 tests; VREG_IDX/HINT_IDX users rely on table_size = size slots (the sentinel `size` is in range of size+? tables only if they check) - see Open.

**Tried.**  out/a.c, out/b.c ran 6 of 8 lines, same; the sentinel returns (114, 118) did not run.

**Open.**  Whether every table user allocates size+? slots: tables are `size` long, so the `size` sentinel must be rejected by `idx < size`; callers seen (regalloc.c:1082, HINT_IDX) do or rely on it; others in regalloc_scan.c not individually read.

## `ra_vidx_vreg`

- hash: cec443c458
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Inverse of ra_vidx: the encoded vreg of dense index idx.

**Needs.**  1. 0 <= idx < size and idx is a real slot, not the filler.
2. When a type has count 0 the next type's base equals it, so the test order PARAM, TEMP, VAR picks the non-empty type.

**Checked by.**  1. callers regalloc.c:477-480, 559-562 only reach it for started intervals.
2. the descending ?: order at 125-127: an empty TEMP (base==PARAM base) is only chosen when idx>=PARAM base, which is tested first.

**Tried.**  out/a.c ran all lines, same.

**Open.**  nothing

## `ra_o0_direct`

- hash: 290db85aa3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 when optimisation is 0 and the function has no inline asm (the -O0 fast RA path).

**Needs.**  1. Must agree with the same condition inlined at generators/regalloc.c:850.
2. ir->inline_asm_count is final when the allocator runs.

**Checked by.**  1. regalloc.c:850 duplicates the expression; identical today (NOTHING enforces that they stay equal).
2. inline asm is counted at IR build time, before allocation.

**Tried.**  out/a.c, out/b.c (inline asm under __TINYC__, same) ran it.

**Open.**  Duplicate of the condition at generators/regalloc.c:850 can drift.

## `ra_coalesce_pos`

- hash: 397d2c4f2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Position part of the coalesce representative's vreg, or -1 when not merged.

**Needs.**  none beyond the types (trace lines only)

**Checked by.**  n/a

**Tried.**  no program: its one caller is an RA_DBG trace line (regalloc_scan.c:2428), not gated by TCC_RA_TRACE_FUNC (no ra_trace_on() around it) but by the compile-time log switch: RA_DBG is LOG_LS (regalloc_priv.h:66), TCC_LOG(LS, ...) expands to `if (TCC_LOG_LS) fprintf(...)` (support/log.h:178), and TCC_LOG_LS defaults to TCC_LOG_ALL = 0 (log.h:36-37, 73-74), so the arguments are never evaluated in any normal build (rework 2026-12-10).

**Open.**  unreachable: only from debug tracing: the one caller in source/ is the RA_DBG line at regalloc_scan.c:2428 (grep ra_coalesce_pos), which runs only in a compiler built with -DTCC_LOG_LS=1 or -DTCC_LOG_ALL=1; the judged armv8m-tcc and x86_64-tcc are built with neither.

