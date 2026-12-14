# source/opt/ssa/engine/driver.c

## `tcc_ir_ssa_opt_register_target`

- hash: b9637f4344
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the target generator table and its count in file statics.

**Needs.**
1. the table outlives the compile and `count` matches it.

**Checked by.**
1. ssa_opt_arm.c: tcc_ir_ssa_opt_arm_register passes the static ssa_gen_arm with sizeof-derived count.

**Tried.**  n/a

**Open.**  nothing

## `ssa_opt_run_gens`

- hash: 8e9d52e079
- status: draft
- report: ssa-run-gens-second-generator-per-opcode-never-runs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For each non-NOP instruction runs only the first generator registered for its opcode and sums the change counts.

**Needs.**
1. every generator of an opcode gets a chance (a generator that declines lets the next try)
2. gens[g].op indexes first[] in range (checked, line 51); instr op is a valid index
3. a generator that rewrites/NOPs instruction i leaves ctx->ir consistent for the loop (ir re-read each iteration, lines 54-55)

**Checked by.**
1. NOTHING (line 56-57 call only first[op]; known report)
2. line 51 range check; op of instructions is < TCCIR_OP_COUNT by IR construction
3. line 54 re-reads next_instruction_index and compact_instructions each iteration

**Tried.**  Condition 1: covered by the open report; no new program. A fallback/main run with address-taken and promoted loops with mul+add (out/a.c) gave identical output at all levels.

**Open.**  ssa_opt_run_gens reports

## `ssa_orphan_cmp_nop`

- hash: aa7c9318bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Callback that NOPs instruction i for orphan_cmp_elim via ssa_opt_nop_instr.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  g1.c (if/else arms that fold equal, leaving the CMP without a reader): 3 of 3 lines ran, same.

**Open.**  nothing

## `ssa_gate_open`

- hash: c04ed4412a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether a schedule entry's gate (option/optimize level) allows it to run.

**Needs.**  none beyond the types (unknown gate defaults to open; a closed gate only skips an optimization)

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ssa_run_one`

- hash: 7791eb82ed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs one pass unless it is already known clean at this generation or disabled, bumps the generation on change, records clean otherwise, then dumps.

**Needs.**
1. generation is bumped whenever the IR changed since any slot was marked clean (pass return count must be >0 for any change)
2. slots shared by a pass listed twice name the same pass (same fn, gate)
3. a gated-off pass is safely 'clean' (gate depends only on options, fixed per run)

**Checked by.**
1. line 162-163 bumps on c>0; relies on every pass reporting its changes (NOTHING in this function; callers' direct ssa_opt_dce calls at 304/357 follow a bump or run last)
2. table at 190-266: the duplicate slots (cprop, fold, tmp_block_const, branch, dce) have identical fn and gate
3. line 161 gate evaluated per call; options constant

**Tried.**  Looked for a pass that changes the IR but returns 0 so a stale clean_at hides work: none found by reading the schedule; out/a.c exercised main+fallback loops, no difference. Unreported changes inside individual passes are not this file's.

**Open.**  Whether any of the ~35 passes can change IR while returning 0.

## `ssa_run_list`

- hash: d1104f0d86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs each pass of a list through ssa_run_one and sums the counts.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ssa_run_orphan_cmp`

- hash: 06c0f8b535
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wraps orphan_cmp_elim_ex with the SSA NOP callback.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ssa_run_target_gens`

- hash: 379c39c3c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the registered target generators once via ssa_opt_run_gens.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_ssa_opt_run`

- hash: c854ec5ce6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the SSA schedule: main loop (max 5) with target gens, addr_reassoc once, bool_norm, convergence tail, then guard_collapse; returns total changes.

**Needs.**
1. bool_norm and setif_mask_fold are not interleaved (bool_norm after the loop)
2. addr_reassoc runs after target gens and is followed by DCE
3. guard_collapse's known_clean is true only if load_cse, cprop, fold, branch were clean at the final generation
4. target gens are registered when called (target_gens non-NULL)

**Checked by.**
1. lines 306-310: bool_norm after the loop
2. lines 303-304
3. lines 325-328 compare clean_at with the current generation; a pass disabled by TCC_DISABLE_PASS or never run leaves clean_at != generation, so known_clean is 0 (safe)
4. line 295 checks NULL/count

**Tried.**  A disabled pass sets nothing; a gated-off one counts as clean. Stale-clean needs an unreported change (see ssa_run_one). The dce after addr_reassoc (304) bumps nothing itself, but run_one had already bumped. No program differed.

**Open.**  known_clean relies on passes reporting changes; the tail loop does not set a flag when the 8-round cap hits with ch>0.

## `tcc_ir_ssa_opt_run_fallback`

- hash: 3ceec2049c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the fallback schedule (up to 5 rounds with guard_collapse), bool_norm, target generators, and addr_reassoc; returns total changes.

**Needs.**
1. every change is followed by another round or by the later passes
2. guard_collapse runs with no skipping (known_clean 0); generation bumped each round (line 346)
3. run_target's changes (not counted via a run_one) do not leave addr_reassoc/clean_at stale: addr_reassoc first runs after it

**Checked by.**
1. lines 341-350 loop until no change (cap 5)
2. lines 345-346
3. line 363: addr_reassoc's slot unset before this point in r

**Tried.**  out/a.c with address-taken locals exercised this path (lines 357, 364 not reached).

**Open.**  The cap of 5 rounds leaves possibly unconverged but still correct code.

## `tcc_ir_ssa_opt_run_target`

- hash: b8aa7a9440
- status: draft
- report: mla-fuse-ssa-mul-result-two-defs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs target generators up to 3 times, with cprop and DCE between rounds; returns the generator changes.

**Needs.**
1. cprop/dce clean up after generators
2. a generator returning >0 exactly when it changed the IR

**Checked by.**
1. lines 379-380
2. NOTHING in this function; per-generator (see mla-fuse-ssa-mul-result-two-defs.md)

**Tried.**  Not reached by programs beyond 3 rounds; lines 377-380 not covered by my program.

**Open.**  Generators' own conditions belong to ssa_opt_arm.c.
