# source/opt/flat/loop/reroll.c

## `reroll_rewrite`

- hash: 4662ee05d9
- status: draft
- report: reroll-label-entry-skips-counter-init.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces N copies of a P-instruction run with `counter = 0`, one copy, `counter++`, `CMP counter,N`, `JUMPIF <` back.

**Needs.**
1. The N copies compute what N executions of copy 0 compute, including values read after the run.
2. No entry into copies 1..N-1.
3. Every jump or switch entry to the run's start goes through the counter init.
4. Every label entry (`goto *p`, `asm goto`) to the run's start goes through the counter init.
5. The back-edge goes to the body, not the init.
6. Entries to the instruction after the run still skip the loop; the fall-through reaches ADD/CMP.
7. The counter is a fresh vreg.
8. No flags set before the run are read inside it or after it (the new CMP overwrites them).
9. Frame objects and scopes inside the run stay live across the whole loop.
10. A failed insert leaves valid IR.

**Checked by.**
1. reroll.c: reroll_is_safe, block_matches (not audited here).
2. reroll.c:215 (block_matches), 264 (body_safe_periods).
3. 477-495.
4. NOTHING: broken, see report.
5. 474, 509-512, 518.
6. loop_ir_mutate.c: insert_instr_at (shifts targets >= pos).
7. 462.
8. NOTHING.
9. 520.
10. NOTHING: 456-460 has already NOPed the copies when 472 returns, so the comment "leave IR untouched" is false; 500, 505, 513 leave a partial loop.

**Tried.**
- 3: switch entry at the run start (`sw2.c`), `goto` to it inside a loop (`jmp_in.c`), setjmp before the run (`sj.c`): same.
- 6: run at the function's end with an early return (`end.c`): same. A label after the run was in `after.c`/`lab_after.c`, but those fail through 4, so it is not isolated.
- 8: comparison result reused by calls in the run (`fl.c`): same; no shape with flags live across the run boundary was produced.
- 9: inlined body with a local array ending in the run (`scope.c`): same.
- 10: not attacked; needs the operand pool limit.

**Open.**
- `run_safe_no_external_use` (reroll.c:352) reads three operands, not the fourth (MLA accumulator, SELECT condition, index scale); not attacked.
- block_matches and operand_equiv (condition 1) were not reviewed.
- `out/sw.c` also hits at -O1: known report global-sl-fwd-misses-switch-table-targets.md (by its irexec pass, `global_sl_fwd`).

## `vrmap_init`

- hash: df0b44f091
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates a 32-entry src/dst rename map with count 0.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrmap_free`

- hash: 6aab614879
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the map arrays and zeroes the map.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrmap_reset`

- hash: 2bfcb84e91
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Empties the map without freeing it.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrmap_bind`

- hash: 8cb546b882
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binds src->dst keeping the map injective; returns 0 on conflict, 1 otherwise.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrset_init`

- hash: b53fbcaa32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates a 16-entry empty vreg set.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrset_free`

- hash: df4511f58c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the set array and zeroes the set.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrset_reset`

- hash: 88fab1609a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Empties the set.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrset_contains`

- hash: 4ff10ec474
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear membership test.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `vrset_add`

- hash: 11262d3b3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds v unless present; doubles the array when full.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Ran under t1.c, same output.

**Open.**  nothing

## `op_is_unsafe_for_reroll`

- hash: b4633a2229
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for NOP, RETURN_ADDRESS and any op with a hazard bit other than call/mem/flags/hint, which cannot be rerolled.

**Needs.**
1. Every op whose repetition is not equivalent to a loop is flagged unsafe (jumps, labels, asm, etc.).
2. Ops with mem, call, flag effects are handed to operand compare.

**Checked by.**
1. IR_HZ_FROM_OP bits in op_props (source/ir/op_props.h); NOP/RETURN_ADDRESS explicit at 113.
2. block_matches: operand_equiv per operand; body_safe_periods: jump-target and call-group checks.

**Tried.**  Compared with the hazard table by reading; the program t1/t2 reached it (line 114 only for NOP) and gave the same output.

**Open.**  Whether a flags-set op whose flags are read after the run (outside P) is rejected elsewhere; not examined.

## `call_meta_src2_equiv`

- hash: 7f6580ccb1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1/0 whether two call-meta src2 immediates agree in their low 16 bits, or -1 to defer.

**Needs.**
1. Only the call_id (high 16) may differ; argc/param-index equal.
2. Non-IMM32 operands fall to the default compare.

**Checked by.**
1. line 127 masks 0xFFFF.
2. lines 125-126 return -1.

**Tried.**  t2.c (calls in unrolled run) did not reach it. t1.c and out/t4.c (verifier) ran only its "not a call-meta op" return (line 123); the IMM32 test and low-16-bit compare (125-127) were not reached.

**Open.**  A call whose callee is a vreg (indirect call) is compared in src1 by operand_equiv; not run. Zero-argument CALL meta with no id (none operand) is handled by operand_equiv none-none.

## `operand_equiv`

- hash: 0122c5aa13
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether operand b of iteration k is the renamed image of operand a of the base iteration.

**Needs.**
1. Same shape/type/signedness/constness.
2. Vregs: internal ones bind consistently and injectively, external ones identical.
3. STACKOFF/VREG with vreg>=0: offset/deref differences between a and b are irrelevant.
4. Constants and symbol refs equal including addend and flags.
5. 64-bit constants compared by value.

**Checked by.**
1. lines 142-144, 160-169.
2. 155-157 and vrmap_bind; the identity-only restriction is in run_has_identity_rename (reroll.c:381-391), the other path is run_safe_no_external_use.
3. NOTHING for STACKOFF with vreg>=0 (only vreg compared; imm32 ignored, 145-157) and for is_lval on vlike operands (139-141 ignore it).
4. 184.
5. 178.

**Tried.**  3: t1.c (struct fields at different offsets stored, then read through a volatile pointer) gave the same output; the front end evidently lowers fields through ADD/LEA so STACKOFF with vreg>=0 and differing offset never appeared. Not proven impossible.

**Open.**  Whether a STACKOFF with vreg>=0 can carry a distinct offset, and whether is_lval can differ on vlike operands of the same opcode. Known report reroll-label-entry-skips-counter-init.md concerns entry labels, not this function.

## `extra_operand_equiv`

- hash: 444489f548
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares the 4th operand slot (scale/accum/cond) for LOAD_INDEXED, STORE_INDEXED, MLA, SELECT; 1 otherwise.

**Needs.**
1. Every op that has a slot-3 operand is listed.

**Checked by.**
1. NOTHING: the list is four opcodes while other code tests ir_op_has(op, IROP_A_SLOT3) (e.g. loop_unroll.c:26); an op with SLOT3 not in the list has the slot ignored.

**Tried.**  t2.c never reached it. out/t4.c (added by the verifier: manually unrolled `s += *p++ * k`, `x = x > k ? ... : ...`, `*d++ = *s++ * k + 1`, `h = h * 31u + *p++`) ran it (5 of 8 lines, the "no slot 3" return; 198-200 not reached), judged same. No program checked other SLOT3 ops (UMAAL and SMLAxy are made by RA-time fusions in source/opt/ra/, after reroll, by reading).

**Open.**  Which opcodes carry IROP_A_SLOT3 besides the four; whether any can reach reroll (op_is_unsafe permits them).

## `block_matches`

- hash: 19c699db16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 iff iteration k of the run equals iteration 0 op by op under a single injective vreg renaming.

**Needs.**
1. Same op, barrel shift, same operands under renaming.
2. No jump target inside iteration k>=1.
3. Map reset per k.

**Checked by.**
1. 211, 213, 216-225.
2. 215.
3. 207.

**Tried.**  t1.c reached 15/17 lines with same output; reroll-label-entry-skips-counter-init.md is the known entry-label bug (iteration 0 target, not checked here by design).

**Open.**  Interaction with qb->is_jump_target at k=0 not checked here (known report). Predicate flags/condition fields of JUMPIF are compared through operands only.

## `collect_body_defs`

- hash: a4fa2b5603
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Collects the vregs defined by VREG/STACKOFF dests in [base,base+P) into defs.

**Needs.**
1. Every vreg written in the body is in defs (else it is treated as external and compared strictly, which is conservative).

**Checked by.**
1. 237-241; dests of other tags (e.g. LOCAL/LLOCAL/SYMREF) are skipped, which only makes more vregs external.

**Tried.**  Reached by t1.c; conservative direction.

**Open.**  nothing

## `body_safe_periods`

- hash: f089fa8e9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  safe[P]=1 iff the first P instructions at base hold no unsafe op, no inner jump target, and every call group (params..call) is whole.

**Needs.**
1. No unsafe op (NOP, return-address, other hazards) in the prefix.
2. No jump target at i>0.
3. Each CALL with argc != 0 has all its params inside the prefix; params with a call outside are rejected via open groups.
4. Params/calls with non-IMM32 src2 reject.
5. Iterations 1..N-1 need the same, which block_matches guarantees (same ops, low 16 bits of the call meta, no jump targets).

**Checked by.**  1: line 263. 2: line 264. 3: lines 272-285. 4: lines 267, 275. 5: reroll.c: block_matches (215, 221).

**Tried.**  Nothing with NOTHING. p1.c (call-free) ran all 25 lines.

**Open.**  Calls with argc 0 skip tracking; params before such a call are not matched to it (untracked), left to the backend.

## `count_op_repeats`

- hash: abaf99f49f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Opcode-only upper bound on the repeat count of the P-body.

**Needs.**  none beyond the types. (It must not undercount relative to block_matches, which also compares ops first: holds.)

**Checked by.**  line 300 compares the same field block_matches compares first.

**Tried.**  p1.c ran all 12 lines.

**Open.**  nothing.

## `count_repeats`

- hash: 588223efe0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Number of consecutive blocks, from base, that block_matches iteration 0, each under its own fresh rename map.

**Needs.**
1. Each iteration k is compared with iteration 0 (not with k-1), so the renames of different iterations are independent.
2. The run stays inside next_instruction_index (line 313).

**Checked by.**  1: by construction, the consumers (reroll_is_safe) must cope; run_has_identity_rename does not (see reroll_is_safe). 2: line 313.

**Tried.**  p3.c: iteration 3 renames x->y while iteration 1 is identity: counted 4 repeats.

**Open.**  nothing beyond reroll_is_safe.

## `run_safe_no_external_use`

- hash: 2bf3ae3057
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff no vreg that is a dest inside the run is named (dest/src1/src2) by an instruction outside it.

**Needs.**
1. Every vreg written in the run is in the set, all iterations (loop 333-345 covers run_lo..run_hi).
2. Every operand of every outside instruction is checked, including the fourth slot.
3. Jump targets and indirect/other uses of a vreg do not matter beyond named operands.

**Checked by.**  1: lines 333-345. 2: lines 352-356 look at dest, src1, src2 only; NOTHING for the scale/accum/cond slot (line 198 of extra_operand_equiv shows a 4th slot for LOAD_INDEXED, STORE_INDEXED, MLA, SELECT). 3: NOTHING.

**Tried.**  The 4th slot: a vreg defined in the run and read only as the index/accum/cond of an outside op. Not run in a program (no program budget spent); in practice vregs defined in a run of data ops also used by the following op usually appear in src1/src2 too. Not shown to be reachable.

**Open.**  4th-slot reads (MLA accum, SELECT condition, indexed scale) outside the run. Also tags other than VREG/STACKOFF are skipped (a vreg inside a SYMREF/other operand is not seen).

## `run_has_identity_rename`

- hash: 2250e7cb6a
- status: draft
- report: reroll-identity-rename-checks-only-iteration-1.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff iteration 1 matches iteration 0 with every internal def mapped to itself.

**Needs.**
1. The same holds for every iteration 1..N-1, because the result lets reroll_is_safe skip the external-use scan.
2. Only the first P instructions' defs are the internal set.

**Checked by.**  1: NOTHING (block_matches is called with k=1 only, line 382). 2: collect_body_defs.

**Tried.**  p3.c (hit): x^=b; x-=c; x^=d three times, then the same on y; iteration 3 maps x->y, tcc -O2/-Os prints 2 and 1496 instead of 4294967216 and 1558.

**Open.**  nothing.

## `reroll_deref_operand`

- hash: 9c74294bc0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the operand has a vreg and is read through it (not a plain vreg value). Cost-model only.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  none; a wrong answer changes only whether a reroll happens, as the rewrite itself is gated elsewhere.

**Open.**  nothing.

## `reroll_body_moves_only_data`

- hash: 29f24e9ffb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the body has at most two memory accesses and only data-move ops, in which case rerolling is skipped (cost model).

**Needs.**  none beyond the types: returning 1 only suppresses a reroll; returning 0 leaves it to the safety checks.

**Checked by.**  n/a

**Tried.**  p1.c ran 15 of 16 lines.

**Open.**  nothing.

## `reroll_is_safe`

- hash: e092289fdd
- status: draft
- report: reroll-identity-rename-checks-only-iteration-1.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the run may be rerolled: iteration-1 rename is the identity, or nothing defined in the run is named outside it.

**Needs.**
1. Final values of every vreg the run defines are the same after the reroll, or unused.
2. The identity shortcut holds for all N iterations.

**Checked by.**  1: run_safe_no_external_use line 349-369 (when the shortcut fails). 2: NOTHING.

**Tried.**  p3.c hit (see run_has_identity_rename).

**Open.**  The 4th-slot gap in run_safe_no_external_use.

## `ssa_opt_reroll`

- hash: 5e85723838
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: calls tcc_ir_opt_reroll.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  none.

**Open.**  nothing.

## `tcc_ir_opt_reroll`

- hash: 948deafc1e
- status: draft
- report: reroll-operand-equiv-ignores-vreg-flags.md, reroll-identity-rename-checks-only-iteration-1.md, reroll-label-entry-skips-counter-init.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans flat IR for `N >= 4` consecutive structurally equivalent blocks of period `P in [3, 32]` and rewrites the longest safe run into a counted loop via `reroll_rewrite`.

**Needs.**
1. Period `P` fits in `[REROLL_MIN_PERIOD, max_P]` with `i + REROLL_MIN_REPEATS * P <= n` and `N >= REROLL_MIN_REPEATS`.
2. Body `[base, base+P)` contains no unsafe op, no inner `is_jump_target` (`i > 0`), and keeps every call-param/call group whole; iterations `1..N-1` contain no `is_jump_target`.
3. `block_matches` only matches instructions whose opcodes, barrel shifts, and operands are semantically equivalent (including `is_unsigned`, `is_lval`, `is_local`, `is_llocal`, `is_const`, `is_param`, and 4th-slot operands for all `IROP_A_SLOT3` ops).
4. Cross-iteration renaming (`internal_defs` via `collect_body_defs`) only renames vregs genuinely defined in `[base, base+P)`, not pointer-use `dest` operands of `STORE`/`STORE_INDEXED`/`STORE_POSTINC` or `FUNCPARAMVAL`.
5. `reroll_is_safe` ensures either every iteration `1..N-1` has identity rename on `internal_defs`, or no vreg written in `[run_lo, run_hi)` is referenced outside `[run_lo, run_hi)` (including 4th-slot `IROP_A_SLOT3` operands).
6. Rewriting updates all control-flow entries to `[base, base+P*N)` (including `ir->label_pos` for `goto *p` and `asm goto`) to enter at the counter init `base`, sets `is_jump_target` on `body_start`, widens `frame_objs`, and advances `i` past the rewritten loop.

**Checked by.**
1. `reroll.c`: lines 529, 539, 544-546, 550, 574, 578.
2. `reroll.c`: `body_safe_periods` lines 255-287, `block_matches` line 215.
3. `reroll.c`: `block_matches` lines 211-226, `operand_equiv` lines 130-188, `extra_operand_equiv` lines 191-201 — **NOTHING** for `is_unsigned`, `is_lval`, `is_local`, `is_llocal`, `is_const`, `is_param`, and `u.imm32` (`vr >= 0`) in the `va_is_vlike && vb_is_vlike` branch (lines 141-158), and **NOTHING** for `FMA`/`FMS`/`FNMS`/`UMAAL`/`SMLABB..SMLATT` in `extra_operand_equiv` (lines 195-196).
4. **NOTHING** (`collect_body_defs` lines 236-241 does not filter out non-defining `dest` operands such as `STORE` addresses).
5. `reroll.c`: `reroll_is_safe` lines 441-450 — **NOTHING** for iterations `2..N-1` in `run_has_identity_rename` (known open bug: `docs/bugs/reroll-identity-rename-checks-only-iteration-1.md`), and **NOTHING** for `IROP_A_SLOT3` external uses in `run_safe_no_external_use` (lines 352-356).
6. `reroll.c`: `reroll_rewrite` lines 477-496, 518-520, 590 — **NOTHING** for `ir->label_pos` (known open bug: `docs/bugs/reroll-label-entry-skips-counter-init.md`).

**Tried.**  `p24_reroll_out_signed_unsigned.c` confirmed **`hit`** (`-O2`, `-Os`: `-195` vs `2365`; `irexec: ssa:reroll`) on condition 3 (`operand_equiv` ignoring `is_unsigned`); filed `reroll-operand-equiv-ignores-vreg-flags.md`. `p01_reroll_store_param.c`, `p15_reroll_mla_slot3_v2.c`, `p25_reroll_out_hardfloat_itof.c`, `p26_reroll_copy_only.c`, `p30_reroll_copy_only_ptr.c` ran `same` (41/42 lines of `tcc_ir_opt_reroll` covered overall).

**Open.**  Condition 4 (`STORE` `PARAM` `dest` in `collect_body_defs`) was blocked from triggering because `tccgen` loads `PARAM` pointers into fresh `TEMP`s before `STORE`; `run_safe_no_external_use` missing `IROP_A_SLOT3` external uses was blocked before `ssa:reroll` because `gens_fusion` skips `VAR` accumulators (`is_lval`).
