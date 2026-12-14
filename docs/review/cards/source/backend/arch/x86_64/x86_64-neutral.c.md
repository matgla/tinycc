# source/backend/arch/x86_64/x86_64-neutral.c

## `tcc_gen_machine_dry_run_get_scratch_regs_pushed`

- hash: 04305e3092
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_dry_run_get_scratch_regs_pushed returns 0: no scratch registers pushed (x86_64 has no discovery run).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_dry_run_set_prolog_pushes`

- hash: 6ea189f414
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_dry_run_set_prolog_pushes does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_dry_run_set_rehearsal`

- hash: 733e0fc35c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_dry_run_set_rehearsal does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_end_instruction`

- hash: 777ab171d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_end_instruction does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_frame_word_pair_set_enabled`

- hash: 7bb3ee6bf4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_frame_word_pair_set_enabled does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_imm_cache_invalidate_live`

- hash: 4fe238dfcf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_imm_cache_invalidate_live does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_imm_cache_reset`

- hash: 0058bc99e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_imm_cache_reset does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_insn_scratch_count`

- hash: 3004ee839d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_insn_scratch_count returns 0 scratch allocations.

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_insn_scratch_exclude`

- hash: f8f481eafd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_insn_scratch_exclude returns an empty exclusion mask.

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_insn_scratch_reset`

- hash: bf8c009965
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_insn_scratch_reset does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_insn_scratch_save_count`

- hash: 21b1cba013
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_insn_scratch_save_count returns 0 saves.

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_insn_scratch_saves_mask`

- hash: 6469efe153
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_insn_scratch_saves_mask returns an empty save mask.

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_interleaved_word_copy`

- hash: 61bceaaf64
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_interleaved_word_copy returns 0 having emitted nothing: "no plan beats word-at-a-time copy".

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  b.c (verifier): word copies within one array through one pointer (up, overlapping, down) reach it at -O1+; it declines, the word-at-a-time copy is emitted, same. a.c did not reach it.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_mov_coalesce_reset`

- hash: d5ff74601d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_mov_coalesce_reset does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_mov_equiv_reset`

- hash: 5e3faeb736
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_gen_machine_mov_equiv_reset does nothing (no-op stub on the neutral x86_64 backend).

**Needs.**  none beyond the types (trivial; the ARM version is the real one, the stub's "nothing to do / no" answer is the safe default).

**Checked by.**  n/a.

**Tried.**  a.c, b.c (verifier, x86_64 judge): ran, same.

**Open.**  nothing. Callers in codegen.c are shared with the ARM backend; an x86_64 build whose caller relied on a non-zero answer would be a caller bug.

## `tcc_gen_machine_mul_const_add_fused_mop`

- hash: 57254d727b
- status: draft
- report: mul-const-add-fuse-both-addends-mul-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Always returns 0 ("not fused"), so the caller emits separate MUL and ADD.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (`a * 5 + b`, `a * 12 + b + c`): returns 0, the caller emits MUL and ADD; the open report (Thumb-only fusion) cannot occur here. (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_outline_analyze`

- hash: ea06ac45e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 0: no outlining candidates on x86_64.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c did not run it: its only call site (codegen.c:7331) is reached only when tcc_gen_machine_outline_enabled() (or outline_planned/outline_capturing, set from it) is nonzero, and on x86_64 it returns 0. No program can run it (verification, claude-opus-5-5).

**Open.**  unreachable: only call codegen.c:7331 (only when outline_capturing, set at codegen.c:5007 under outline_enabled()); this x86_64 copy is linked only into x86_64-tcc, where tcc_gen_machine_outline_enabled (x86_64-neutral.c:211) returns 0, so the chain never starts; armv8m-tcc uses thumb-outline.c instead.

## `tcc_gen_machine_outline_capture_begin`

- hash: 27a5b11bbd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c did not run it: its only call site (codegen.c:5008) is reached only when tcc_gen_machine_outline_enabled() (or outline_planned/outline_capturing, set from it) is nonzero, and on x86_64 it returns 0. No program can run it (verification, claude-opus-5-5).

**Open.**  unreachable: only call codegen.c:5008 (inside `tcc_gen_machine_outline_enabled() &&` at codegen.c:5005); this x86_64 copy is linked only into x86_64-tcc, where tcc_gen_machine_outline_enabled (x86_64-neutral.c:211) returns 0, so the chain never starts; armv8m-tcc uses thumb-outline.c instead.

## `tcc_gen_machine_outline_capture_end`

- hash: 411f759829
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c did not run it: its only call site (codegen.c:7330) is reached only when tcc_gen_machine_outline_enabled() (or outline_planned/outline_capturing, set from it) is nonzero, and on x86_64 it returns 0. No program can run it (verification, claude-opus-5-5).

**Open.**  unreachable: only call codegen.c:7330 (only when outline_capturing, set at codegen.c:5007 under outline_enabled()); this x86_64 copy is linked only into x86_64-tcc, where tcc_gen_machine_outline_enabled (x86_64-neutral.c:211) returns 0, so the chain never starts; armv8m-tcc uses thumb-outline.c instead.

## `tcc_gen_machine_outline_enabled`

- hash: ff82a69812
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: outlining is off. Callers (codegen.c:5005) short-circuit before prolog_saved_lr.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_outline_function_end`

- hash: 61fda51717
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c did not run it: its only call site (codegen.c:7319) is reached only when tcc_gen_machine_outline_enabled() (or outline_planned/outline_capturing, set from it) is nonzero, and on x86_64 it returns 0. No program can run it (verification, claude-opus-5-5).

**Open.**  unreachable: only call codegen.c:7319 (only when outline_planned, set only by outline_analyze at codegen.c:7331); this x86_64 copy is linked only into x86_64-tcc, where tcc_gen_machine_outline_enabled (x86_64-neutral.c:211) returns 0, so the chain never starts; armv8m-tcc uses thumb-outline.c instead.

## `tcc_gen_machine_outline_op_end`

- hash: e2ff3ae679
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c did not run it: its only call site (codegen.c:5119) is reached only when tcc_gen_machine_outline_enabled() (or outline_planned/outline_capturing, set from it) is nonzero, and on x86_64 it returns 0. No program can run it (verification, claude-opus-5-5).

**Open.**  unreachable: only call codegen.c:5119 (only when outline_planned, set only at codegen.c:7331); this x86_64 copy is linked only into x86_64-tcc, where tcc_gen_machine_outline_enabled (x86_64-neutral.c:211) returns 0, so the chain never starts; armv8m-tcc uses thumb-outline.c instead.

## `tcc_gen_machine_outline_op_start`

- hash: 5d503a63e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c did not run it: its only call site (codegen.c:5211) is reached only when tcc_gen_machine_outline_enabled() (or outline_planned/outline_capturing, set from it) is nonzero, and on x86_64 it returns 0. No program can run it (verification, claude-opus-5-5).

**Open.**  unreachable: only call codegen.c:5211 (only when outline_planned, set only at codegen.c:7331); this x86_64 copy is linked only into x86_64-tcc, where tcc_gen_machine_outline_enabled (x86_64-neutral.c:211) returns 0, so the chain never starts; armv8m-tcc uses thumb-outline.c instead.

## `tcc_gen_machine_outline_reset`

- hash: 1e3f5a08a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_outline_suppressing`

- hash: 96b68b6589
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: nothing suppresses the cbz/peephole paths at codegen.c:5336, 5568, 5603.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_pad_could_widen`

- hash: 4b7d69c7de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: no padding widening (codegen.c:5111 then treats the tail as fixed). Right for x86_64, which has no Thumb narrow/wide encoding choice.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_peepholes_set_enabled`

- hash: 3f22ebd84a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Ignores its argument; no peepholes in this backend.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_pool_entries_total`

- hash: 68dcacd75c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: no literal pool on x86_64.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_pool_flushes_total`

- hash: f1f32b4712
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0 always, so the check at codegen.c:6753 (flush count unchanged) is always true; fine with no pool.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c (x86_64-tcc, every level): 2 of 2 lines ran, same (verification, claude-opus-5-5).

**Open.**  nothing.

## `tcc_gen_machine_prolog_saved_lr`

- hash: 02a0566f24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 0: no LR saved by the prologue (x86_64 has no LR); only consulted after outline_enabled, which is 0.

**Needs.**  none beyond the types.

**Checked by.**  trivial: constant stub, nothing to check.

**Tried.**  x1.c did not run it: its only call site (codegen.c:5005) is reached only when tcc_gen_machine_outline_enabled() (or outline_planned/outline_capturing, set from it) is nonzero, and on x86_64 it returns 0. No program can run it (verification, claude-opus-5-5).

**Open.**  unreachable: only call codegen.c:5005 (right operand of `tcc_gen_machine_outline_enabled() &&`); this x86_64 copy is linked only into x86_64-tcc, where tcc_gen_machine_outline_enabled (x86_64-neutral.c:211) returns 0, so the chain never starts; armv8m-tcc uses thumb-outline.c instead.

## `tcc_gen_machine_reg_block_copy`

- hash: 5f46cf269e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 0 ("not done"); the caller falls back to individual accesses.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  Not run by any program: out/b.c (struct copies, interleaved word copies) and out/c.c (`int a = s[0], b = s[1], c = s[2], e = s[3]; d[0] = a; ...` with restrict) did not give ir_codegen_scan_batched_word_copy's shape under x86_64-tcc (same, did not run). Rework 2026-12-10: rw1.c (`*d = g`, `h = *s`, 3- and 4-word structs, -O1 up) and rw3.c (global, pointer and local struct copies at -O0 with a volatile store turning cg_peep on) judged `same`, did not run. x86_64-tcc -dump-ir-passes shows why at -O1 up: ra:load_sink moves the first word's load down to its store (`T3 <-- P1 LOAD_INDEXED #4` after the #8/#12 loads), so the loads no longer walk upwards from the run's start; at -O0 the address ADDs sit between the loads. Third pass 2026-12-10: out/rw3a.c (a frame-resident local struct of 3, 4 and 6 ints, filled through `&s` by a noinline call, then copied out with `*d = s` and `g4 = s`, -O1 up): same, 2 of 2 lines ran, correct output at every level. The frontend batches the copy (all frame-slot LOADs, then the STOREs through the pointer), and ra:load_sink only sinks loads through a pointer TEMP or LOAD_INDEXED, never a frame-slot load (load_sink.c:19-21), so the run reaches ir_codegen_scan_batched_word_copy (codegen.c:3808) with a MACH_BLOCK_COPY_FRAME source.

**Open.**  The x86_64 body is a stub that returns 0 (emit the words one by one), so every caller is safe; nothing open.

## `tcc_gen_machine_reserve_pool_bytes`

- hash: e6412f4e0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; x86_64 has no literal pool.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c (x86_64-tcc): same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_reset_scratch_state`

- hash: 333533c8d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; x86_64 keeps no scratch state.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_rodata_anchor_claim`

- hash: 957ad851a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: no extra prologue register claimed.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_rodata_anchor_get`

- hash: ac947c2ee7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0, where ARM returns -1 for "no anchor".

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  callers (codegen.c:1920, 7568) treat >=0 as a reserved register and OR in bit 0. On x86_64 that only reserves register 0 in ARM-shaped masks (r4-r11 callee-saved masks, 0x0FF0 avail), which excludes bit 0 anyway; no effect seen, not tried.

## `tcc_gen_machine_rodata_anchor_reset`

- hash: ff77f33ebe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_slot_self_copy_set_enabled`

- hash: f21d6b5c26
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; the option is ignored.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_spill_block_copy_free`

- hash: 743bbaeeb5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 0 ("not done"); caller (codegen.c:6020) falls back to the generic copy.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  Not run by the review programs: out/b.c and out/c.c (16 live values, struct copies of spilled locals in a loop) did not give a spill-to-spill copy of 3+ words under x86_64-tcc. Rework 2026-12-10: rw2.c (a 3- and a 5-word local struct copied to another local at -O0, a volatile store in the function so cg_peep is on: load/store word pairs between frame slots) judged `same`, 2 of 2 lines (the stub returns 0, the pairs are emitted one by one; output agrees with the hosts).

**Open.**  nothing.

## `tcc_gen_machine_str_elide_set_enabled`

- hash: d7e569350b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; the option is ignored.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_strldr_cache_reset`

- hash: 492b7b332f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; no cache exists.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_strldr_cache_set_enabled`

- hash: 86f3b60532
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; the option is ignored.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/a.c, b.c, c.c: same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_subs_eq_select_01`

- hash: 08a4474eb1
- status: draft
- report: subs-eq-select-compares-against-deref-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: never offers the CMP+SELECT peephole.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/b.c (`x == 17 ? 1 : 0`, `x != 5 ? 1 : 0`, `x - 9 == 0`): same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_try_ldrd_base`

- hash: 6f3a5186e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: never pairs loads.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/b.c (adjacent int loads through a pointer): same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_try_ldrd_spill`

- hash: 637d1196c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 0: never pairs loads (codegen.c:6853, 6861 then emit single loads).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  Not run by any program: out/b.c and out/c.c (high register pressure) did not give two loads from adjacent spill slots under x86_64-tcc. Rework 2026-12-10: rw1.c sp() (12 live words across calls, -O1 up) and rw2.c pr() (adjacent int locals read back at -O0 with cg_peep on) judged `same`, did not run; -O0 dumps show the reads are `V2 <-- V0 [LOAD]`, not ASSIGN, and the -O0 ASSIGNs read TEMPs, not spill slots. Third pass 2026-12-10: out/rw3b.c (eight to ten loop-carried ints rotated across a call, so the phi copies at the latch read spilled temps into registers back to back: `R7(T36) <-- T18; R3(T37) <-- T19` in the x86_64-tcc -dump-ir listing): same, did not run. objdump shows why: on x86_64 every spill slot is 8 bytes (RA_GPR_SLOT, machine/tccls.h:40; ra_spill_pool_assign rounds every size up to it, ir/regalloc_scan.c; the -O0, address-taken and volatile VAR slots step by RA_GPR_SLOT too, regalloc_scan.c:1716-1721), so two spilled temps are never 4 bytes apart and the off1 + 4 == off2 test at codegen.c:6847/6855 fails.

**Open.**  not reached: on x86_64 the guard needs two consecutive 32-bit ASSIGNs whose sources are MACH_OP_SPILL operands 4 bytes apart. RA spill slots cannot be (8-byte slots, see Tried), so only a frame operand with 4-byte granularity is left: a direct StackLoc lvalue (a struct member slot, machine_op.c:182-199) or a VAR named at an offset (machine_op.c:275-279), or a phi cycle temp (ra_create_phi_temp, regalloc_phi.c:555, sized by btype). Every dump seen reads those through LOAD, not ASSIGN; an ASSIGN pair of that shape was not found. The x86_64 body is a stub that returns 0, so the caller emits the two moves itself.

## `tcc_gen_machine_try_strd_base`

- hash: 253d180d1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: never pairs stores.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed: answer "no"/no-op is always safe.

**Tried.**  out/b.c, c.c (adjacent int stores through a pointer): same, 2 of 2 lines ran.

**Open.**  nothing.

## `tcc_gen_machine_try_strd_imm_base`

- hash: 05cc225d55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Always returns 0 (no STRD pair emitted); arguments ignored.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  out/strd.c (opus verification): all lines ran at the x86_64 judge, same.

**Open.**  nothing.

## `tcc_gen_machine_try_strd_imm_spill`

- hash: 476f97b148
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Always returns 0 (no STRD pair emitted); arguments ignored.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  out/spill.c, strd.c (opus verification): all lines ran at the x86_64 judge, same.

**Open.**  nothing.

## `tcc_gen_machine_try_strd_spill`

- hash: ea80d66a25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Always returns 0 (no STRD pair emitted); arguments ignored.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  out/strd.c (opus verification): all lines ran at the x86_64 judge, same.

**Open.**  nothing.

## `tcc_gen_machine_widen_next_op`

- hash: 0c8511c375
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; x86_64 has no 16->32-bit widening of the next op.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  out/spill.c, strd.c (opus verification): all lines ran at the x86_64 judge, same.

**Open.**  nothing.

## `tcc_gen_machine_widen_next_op_done`

- hash: 93c45c26ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Always returns 0: the armed op was never widened.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  out/spill.c, strd.c (opus verification): all lines ran at the x86_64 judge, same.

**Open.**  nothing.

## `tcc_ir_spill_cache_clear`

- hash: 4aa5ef3516
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; the x86_64 backend keeps no spill cache.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  out/spill.c, strd.c (opus verification): all lines ran at the x86_64 judge, same.

**Open.**  nothing.

## `tcc_ir_spill_cache_invalidate_offset`

- hash: f1c25321e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; nothing is cached, so nothing to invalidate.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  No program can reach it on x86_64: its only caller is the ir/stack.c wrapper tcc_ir_stack_spill_cache_* (stack.c:460-485), which nothing calls; the ARM backend uses its own cache (arm-thumb-gen.c). out/spill.c and out/strd.c did not run it.

**Open.**  Unreached (no caller on x86_64): section incomplete for that reason, not for a defect.

## `tcc_ir_spill_cache_invalidate_reg`

- hash: 80c77e1624
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; nothing is cached, so nothing to invalidate.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  No program can reach it on x86_64: its only caller is the ir/stack.c wrapper tcc_ir_stack_spill_cache_* (stack.c:460-485), which nothing calls; the ARM backend uses its own cache (arm-thumb-gen.c). out/spill.c and out/strd.c did not run it.

**Open.**  Unreached (no caller on x86_64): section incomplete for that reason, not for a defect.

## `tcc_ir_spill_cache_lookup`

- hash: ca617c355f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Always returns -1 (miss), so callers reload from the slot.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  No program can reach it on x86_64: its only caller is the ir/stack.c wrapper tcc_ir_stack_spill_cache_* (stack.c:460-485), which nothing calls; the ARM backend uses its own cache (arm-thumb-gen.c). out/spill.c and out/strd.c did not run it.

**Open.**  Unreached (no caller on x86_64): section incomplete for that reason, not for a defect.

## `tcc_ir_spill_cache_record`

- hash: f6134af065
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op; nothing is ever recorded, which agrees with lookup always missing.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial: the answer "no"/miss is always safe; the caller falls back to the plain path).

**Tried.**  No program can reach it on x86_64: its only caller is the ir/stack.c wrapper tcc_ir_stack_spill_cache_* (stack.c:460-485), which nothing calls; the ARM backend uses its own cache (arm-thumb-gen.c). out/spill.c and out/strd.c did not run it.

**Open.**  Unreached (no caller on x86_64): section incomplete for that reason, not for a defect.

## `tcc_gen_machine_ands_is_direct`

- hash: ee9ff831eb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: no AND operand is encodable as a flag-setting ANDS.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_branch_opt_analyze`

- hash: 4556379d01
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op: no branch-size analysis on x86_64.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_branch_opt_init`

- hash: 9c7eccd63a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_calls_reload_r9`

- hash: 10e65499f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: no R9 reload needed (x86_64 has no R9 static-base register).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  Nothing; trivial, no program (out/opus_stubs.c did not reach it).

**Open.**  Nothing.

## `tcc_gen_machine_can_predicate_alu`

- hash: 7f8bb19191
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: never predicate an ALU op (no IT blocks).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  Nothing; trivial, no program (out/opus_stubs.c did not reach it).

**Open.**  Nothing.

## `tcc_gen_machine_cas_branch_offer`

- hash: 30216b0fe1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  No-op: offer is ignored, so cas_branch_taken stays 0 and the generic compare+branch path is used.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  Nothing; trivial, no program (out/opus_stubs.c did not reach it).

**Open.**  Nothing.

## `tcc_gen_machine_cas_branch_taken`

- hash: 215edf5ec7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: the offer was never taken; *branch_addr is left unwritten.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_cbz_forward_ok`

- hash: ce0e10fbe3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: CBZ never allowed.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_cbz_jump_mop`

- hash: a29183c9d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0 and emits nothing; only reached if cbz_forward_ok said yes, which it never does.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  Nothing; trivial, no program (out/opus_stubs.c did not reach it).

**Open.**  Nothing.

## `tcc_gen_machine_const_needs_pool`

- hash: e659a923c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: no constant needs a literal pool (x86_64 has imm32/movabs; callers global_addr_hoist.c:90,1387 treat 0 as 'cheap constant').

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_alu_takes_imm`

- hash: c4318f8cc6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0: never claims an immediate form; callers materialise the constant in a register (safe direction).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_dry_run_get_lr_push_count`

- hash: a01a4acd22
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_dry_run_get_max_nested_saves`

- hash: f051af6473
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  Nothing; trivial, no program (out/opus_stubs.c did not reach it).

**Open.**  Nothing.

## `tcc_gen_machine_dry_run_get_prolog_pushes_used`

- hash: a9ebb55ec6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  out/opus_stubs.c (verifier, x86_64 judge): same, 2 of 2 lines ran.

**Open.**  Nothing.

## `tcc_gen_machine_dry_run_get_scratch_push_count`

- hash: 3904c57d1b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial stub; the ARM version is not compiled in this backend).

**Tried.**  Nothing; trivial, no program (out/opus_stubs.c did not reach it).

**Open.**  Nothing.
