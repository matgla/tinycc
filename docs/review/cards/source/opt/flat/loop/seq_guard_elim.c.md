# source/opt/flat/loop/seq_guard_elim.c

## `seq_walk`

- hash: aafc0d7867
- status: draft
- report: loop-guard-elim-ignores-computed-goto-into-loop.md
- by: GLM-5.4 (low), 2026-12-03
- kind: rewrites

**Says.**  Walks the flat IR in program order; for a rotated loop (`CMP iv,#lim / JUMPIF exit` in front of a bottom-tested body) whose IV enters with a tracked constant it NOPs the guard pair when the guard is provably not taken (rewrite mode), or answers the entry constant of `query_vreg` at `query_idx` (query mode, used by `loop_rotate.c: rot_guard_provably_folds`).

**Needs.**
1. The IV's value where the guard is tested is the tracked constant on every path that gets there (literal `ASSIGN`, line 607, or the modelled exit of the previous loop, line 564).
2. Nothing between the definition and the guard changes the IV: a direct def drops it (605, 611); a join (575); the stretch is reached only the way the walker came (515, `seq_stretch_private`).
3. An entry by something that is not JUMP/JUMPIF — computed goto (`IJUMP`), `asm goto`, a switch table — into the stretch or into the loop body is seen too (2 is only checked for JUMP/JUMPIF; `seq_region_closed` line 263 rejects indirect jumps only *inside* the region).
4. The IV cannot be written behind the walker's back (address taken, used as a pointer, aliased storage): 533 with `seq_vreg_escapes` (151–188).
5. The loop runs exactly `trip` times and leaves the IV at `entry + trip*step`: sole step def 416 (`seq_region_step` 194–253), no branch out of or into the region except the exit (533, `seq_region_closed` 257–281), guard false at entry (427), trip count and exit value (441–449), non-negative values only (414, 448).
6. The NOPped CMP and JUMPIF have no other reader: the flags are read by nothing but the first live instruction of the body when it is SETIF/SELECT (551–553).
7. After a modelled loop the walker resumes at the loop's exit and skips the join check there (567, 575, 581): right only if 2 holds for the next loop (515 again).
8. NOPs skipped at 498 do not hide a join: only matters through 2, same check.
9. Query mode: the same as 1–2, plus its own target scan 482–492; the answer only gates rotation (`loop_rotate.c: rot_guard_provably_folds`), a wrong answer keeps the guard.
10. Size bound and empty state: 460, 464.

**Checked by.**
1. 607 (ASSIGN with immediate, not 64-bit), 564, 517 — for JUMP/JUMPIF paths only.
2. 605, 611, 575, 515.
3. NOTHING -> loop-guard-elim-ignores-computed-goto-into-loop.md (`seq_region_closed:263` looks inside the region only; `seq_stretch_private:297` and 484 read `seq_branch_target`, which is JUMP/JUMPIF only).
4. 533, 151–188.
5. 414–449, 194–253, 257–281; "exactly once per trip": NOTHING -> loop-guard-elim-step-in-inner-loop.md (a step inside an inner loop is counted once).
6. 551–553 (first live instruction of the body only).
7. 567–568, 515.
8. 498 (via 515).
9. 477–493.
10. 460.

**Tried.**  DIR/judge could not run: all four calls stopped in its coverage-compiler build (`make armv8m-tcc` in glm5b/oc/work/cov, undefined `__gcov_*`, logs out/judge5.log). So there is no coverage count and no verdict; what follows is tcc -O0 against tcc -O1/-O2/-Os (out/all.sh, qemu mps2-an505) against gcc -O2 and clang -O2, with `out/k7_notes.txt`. Whole function reviewed (457–620); helpers read in code.md, not line by line.
- 3, entry into a loop body: `out/k7_cgbody.c` — a computed goto from the end of the function into the body of loop 1 with i = 20. Hosts and tcc -O0 print `50712 50721`; tcc -O1, -O2, -Os print `50712 60722`. With `TCC_DISABLE_PASS=ssa:loop_guard_elim` tcc -O2 prints `50712 50721`. The IR after ssa:loop_guard_elim has the guard of loop 2 NOPped (out/k7_cgbody.dump). Not a known bug in docs/bugs/README.md (no entry for seq_guard_elim / ssa:loop_guard_elim). Judged `hit` 2026-12-04 by Claude: loop-guard-elim-ignores-computed-goto-into-loop.md.
- 3, the same with `asm goto` instead: `out/k8_asmgbody.c` — guard NOPped in the IR too, output right at every level.
- 3, `asm goto` to the exit label of a `for` loop (k14) and into the body of a `for` loop (k15): guards NOPped, output right at every level.
- 3, a switch table into the body: `out/k11_swbody.c` — only the first guard dropped, output right.
- 3, computed goto / `asm goto` / `switch` to a label between `i = 0` and the loop: `out/k1_cgoto.c`, `out/k2_asmgoto.c`, `out/k3_switch.c` — the branch around the indirect jump lands in the stretch, the walker gives up; output right.
- 4: `out/k4_struct.c` (member written through `&s`), `out/k9_union.c` (other union member), `out/k10_stcopy.c` (struct copy) — the IV lives in a stack slot, the CMP reads a load, nothing tracked; output right.
- 5, the chain shape: `out/a_chain.c` and the earlier b–h files in out/ — guards dropped, output right at O0–Os (a_chain); b–h not re-run.
- 6, 8, 9: not attacked beyond the programs above.

**Open.**
- The judge was down the whole session (coverage build, then a python without `pexpect`; both fixed 2026-12-04). `k7_cgbody.c` was re-judged `hit` on 2026-12-04 and filed as loop-guard-elim-ignores-computed-goto-into-loop.md; all 33 programs in out/ re-judged the same day: 4 hit (`k7_cgbody.c`, `g6_asmgoto.c` -> the computed-goto report; `b_inner_rot.c`, `c_inner_top.c` -> loop-guard-elim-step-in-inner-loop.md), 20 same, 9 rejected by the hosts. Likely fix: in `seq_region_closed`, return 0 when an `IJUMP`, `SWITCH_TABLE`/`SWITCH_LOAD` or `INLINE_ASM` with goto labels exists anywhere outside the region whose target may lie in it (or, as `tcc_ir_cfg_flat_has_backedge` does for `IJUMP`, refuse the whole function); fix complexity S.
- 6: a flags consumer that is not the first live instruction was not looked for.
- 5: `compute_trip_count` for an unsigned counter that wraps (known: loop-trip-count-ignores-unsigned-wrap) was not exercised through this pass; the loop takes too long under qemu.
- The earlier session's files g2–g6, h2–h4 in out/ were never judged (judge logs 1–4 are the same build failure).

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; b868b0a35f): `seq_region_step` now rejects a step that a forward branch inside the region jumps over, or that a second backward branch (an inner cycle) spans; the loop's own back edge is the one spanning branch allowed. A backward branch from before the step (a `continue` to the header) is still accepted, which is right: it repeats a trip without the step, so the counter takes the same value sequence and the closed-form exit value holds; only several steps between two exit tests break it. Correct; siblings ptr-iv-exit-subst-step-in-inner-loop and loop-guard-elim-ignores-computed-goto-into-loop stay open.

## `seq_dest_is_direct`

- hash: 592918aa42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when a def writes the vreg itself (non-lval, or lval of a local VAR), 0 when it writes memory through the vreg.

**Needs.**
1. an lval dest through a TEMP/pointer vreg is reported not direct
2. an lval local VAR dest counts as direct only when it really is the variable's own slot

**Checked by.**
1. line 80: VREG_TYPE == VAR is required for lval
2. line 80: irop_is_local(d); the escaping case (address taken) is left to seq_vreg_escapes (caller seq_walk 546)

**Tried.**  p5 (asm "+r"(i) in the loop), p6 (&i passed to a call inside the loop): the walker refused both (seq_region_step / seq_vreg_escapes), verdict same.

**Open.**  nothing

## `seq_next_live`

- hash: 7a10328094
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the first non-NOP instruction at or after i (clamped to 0), or n.

**Needs.**  none beyond the types (trivial).

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `seq_prev_live`

- hash: 66eca984a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the last non-NOP instruction at or before i (clamped to n-1), or -1.

**Needs.**  none beyond the types (trivial).

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `seq_get`

- hash: aac43a5bd0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Looks up the tracked constant of a vreg; 1 and *out on hit, else 0.

**Needs.**  none beyond the types (trivial).

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `seq_set`

- hash: 4caab39411
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records or updates a tracked constant; silently drops the entry when the table is full (SEQ_MAX_TRACK), which only loses facts.

**Needs.**  none beyond the types (trivial).

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `seq_drop`

- hash: a6476a76ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forgets a tracked vreg (swap-remove).

**Needs.**  none beyond the types (trivial).

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `seq_branch_target`

- hash: 793c8043d3
- status: draft
- report: loop-guard-elim-ignores-computed-goto-into-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Target of a JUMP/JUMPIF, -1 for any other op; it does not see IJUMP, SWITCH_TABLE/SWITCH_LOAD or asm-goto targets, which callers rely on as if it saw every edge (see seq_region_closed).

**Needs.**  none beyond the types (trivial).

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `seq_vreg_escapes`

- hash: af64ee699b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when the IV's slot can be written behind the walker: LEA of it, its slot address used as a value, or a dereference through it.

**Needs.**
1. no LEA of the IV anywhere in the function
2. no non-lval STACKOFF operand naming the IV
3. no lval use of the IV vreg that is not a direct local VAR access
4. the scan covers every op that can name the IV (dest, src1 not for calls, src2, MLA accum)

**Checked by.**
1. lines 162-164
2. lines 180-181
3. lines 183-184
4. lines 167-174; the call src1 is skipped on purpose (callee, not an operand)

**Tried.**  p6: &i handed to a noinline callee in the loop body: escapes returned 1, no rewrite (same). p5: inline asm output on the IV: refused in seq_region_step.

**Open.**  Whole-function scan, so an escape after the loop also blocks; conservative. Address escape through inline asm input of a non-LEA form was not constructed.

## `seq_region_closed`

- hash: c4c6412ab9
- status: draft
- report: loop-guard-elim-ignores-computed-goto-into-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when the region holds no IJUMP/SWITCH_TABLE/SWITCH_LOAD, no branch leaves it except exit_br_idx, and no branch from outside lands in it.

**Needs.**
1. no unenumerable control flow inside the region
2. every in-region JUMP/JUMPIF stays in the region
3. no entry from outside the region (any kind of edge)

**Checked by.**
1. line 284
2. lines 288-292
3. NOTHING for edges that are not JUMP/JUMPIF: lines 294-301 only see seq_branch_target edges; IJUMP, SWITCH_TABLE targets and asm goto into the region from outside are not seen

**Tried.**  p4: dense switch (SWITCH_TABLE) with `case 3:` inside the first loop body, entered by a goto-top with i=20 after both loops: -O1/-O2/-Os give 60722, hosts and -O0 50721 (hit). The open report names SWITCH_TABLE in its fix, so this is the same missing condition. p1 (same with 3 cases, lowered to compare chains) is correctly rejected at line 300.

**Open.**  nothing beyond the report

## `seq_stretch_private`

- hash: 3d79c6e2de
- status: draft
- report: loop-guard-elim-ignores-computed-goto-into-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when every JUMP/JUMPIF landing in the stretch [from..to] comes from the previous loop or the loop about to be entered.

**Needs.**
1. no other visible edge lands in the stretch
2. no invisible edge (IJUMP, SWITCH_TABLE, asm goto) lands in it

**Checked by.**
1. lines 316-325
2. NOTHING (same blind spot as seq_branch_target)

**Tried.**  p4 (switch table target in the first loop; the stretch itself was not the target). Visible gotos into the stretch (p1 style) are caught at line 325.

**Open.**  A SWITCH_TABLE case label placed in the stretch itself (between the loops) was not tried; same root cause as the report.

## `seq_refresh_jump_target`

- hash: 08f718fd70
- status: draft
- report: loop-guard-elim-ignores-computed-goto-into-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears is_jump_target of `target` when no JUMP/JUMPIF targets it.

**Needs.**
1. no edge of any kind still targets it (loop_rotate.c has the SWITCH_TABLE aware version, lines ~95-105)

**Checked by.**
1. lines 337-339 for JUMP/JUMPIF only; NOTHING for switch-table default/targets and IJUMP

**Tried.**  Not run alone: it only runs after a guard drop, which p4 reaches only via the report's bug (exit_idx of the dropped guard being a switch label was not built). out/p8.c two() (two do-while loops in a row, legitimate guard drop): 6/8 lines (336, 339 not), same at every level.

**Open.**  A guard dropped whose exit_idx is a SWITCH_TABLE target would lose its join mark: not constructed, likely same fix as the report.

## `seq_loop_exit_value`

- hash: c9c6da8815
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes the IV's exit value from its entry value for a recognised loop; for the rotated shape also requires the guard to be provably passed.

**Needs.**
1. entry and limit non-negative so signed/unsigned comparisons agree
2. exactly one step of constant positive size per trip (seq_region_step)
3. guard value agrees with the trip count
4. exit value fits 0..INT_MAX (no wrap)
5. IV is a full 32-bit int (no narrow wrap)

**Checked by.**
1. line 435
2. line 437
3. lines 442-449, 465
4. line 469
5. the matchers: narrow IVs get extra narrowing ops, so seq_region_step / seq_match_loop do not match (p2, p3 never reached it)

**Tried.**  p2/p3 (unsigned char and unsigned short IVs that wrap): loop not matched, same. p7 (conditional copy-through temp so step is not +4 per trip): rejected because the VAR copy is a LOAD op, not ASSIGN (4 of 30 lines ran).

**Open.**  The copy-through check in seq_region_step does not require the copy to dominate the step, but only a compiler TEMP can be that copy in the IR, so no source program was found.

## `tcc_ir_loop_seq_entry_const`

- hash: 8166078753
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Query wrapper over seq_walk: the constant `vreg` holds on entry to the loop headed at at_idx, or 0; used only as a heuristic gate in loop_rotate.c (rot_guard_provably_folds), where a wrong answer costs code size, not correctness (the guard is kept).

**Needs.**  none beyond the types (trivial).

**Checked by.**  n/a

**Tried.**  out/p8.c calls() (three for loops over one counter with call bodies; loop_rotate asks for the carried entry value): 4/6 lines (646-648 not), same at every level.

**Open.**  nothing

## `tcc_ir_opt_loop_guard_elim`

- hash: e02ec984ea
- status: draft
- report: loop-guard-elim-ignores-computed-goto-into-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass entry: runs seq_walk in rewrite mode and returns the number of zero-trip guards dropped.

**Needs.**
1. function has a back edge
2. the walker's proofs are sound (see seq_region_closed, seq_stretch_private)

**Checked by.**
1. line 656
2. NOTHING for invisible edges (report)

**Tried.**  p4 hit through this pass (TCC_IR_EXEC names ssa:loop_guard_elim).

**Open.**  nothing beyond the report

## `seq_match_loop`

- hash: d093bf3534
- status: draft
- report: loop-guard-elim-ignores-computed-goto-into-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Recognizes a CMP-iv-vs-immediate plus JUMPIF pair as a top-tested loop test or a rotated zero-trip guard in front of a bottom-tested body, and fills a SeqLoop (region, exit, iv, limit, exit condition). It returns 0 otherwise.

**Needs.**
1. The CMP compares one 32-bit vreg (VAR/TEMP) with an immediate, with no shifted operand. The rotated shape needs the same of the back-edge CMP.
2. The JUMPIF target is a forward target inside the function (ji < target <= n).
3. Shape 1: a branch below the JUMPIF really goes back to the CMP, so the pair is the loop test. A jump from outside the region can't enter the loop elsewhere.
4. Shape 2: the back-edge JUMPIF is the last live instruction before the guard target, it targets the body start, and its flags come from the immediately preceding CMP of the same iv.
5. The back-edge condition is invertible, so exit_cond is right.
6. Nothing enters the region except through the pair (computed goto, asm goto, switch table). The caller must check this, because the matcher doesn't.
7. The guard's own limit and condition are not assumed equal to the loop test's.

**Checked by.**
1. 354, 356, 360, 407, 409
2. 366
3. 375-378 (a back branch exists). Entries from outside: seq_walk's seq_stretch_private/seq_region_closed in the caller, which I didn't read. No line here.
4. 369, 395-403 (the preceding CMP is adjacent through seq_prev_live), 399
5. 412-414
6. NOTHING in this function. The open report names the missing guard.
7. 422-423 record the guard pair. The caller's seq_loop_exit_value re-reads the guard operands (not here).

**Tried.**
- a1.c, a2.c, a3.c: continue/break/goto-retry inside while/for/do loops, a guard limit different from the test's, unsigned wraparound, an != test: same.
- b1.c: a 64-bit iv, a shifted-operand CMP, an early goto exit, a signed char iv: same.
- b2.c: a computed goto into the loop and a switch fallthrough into the guard: same. The computed-goto case is the known report, and the pass didn't misbehave here.

**Open.**  Weak: the unmatched lines 355-357, 361, 371, 397, 403, 408-410 and 414 mostly never ran (the 64-bit, barrel-shift and non-VAR/TEMP rejects, and the rotated-shape rejects). seq_stretch_private, seq_region_closed and seq_region_step were not reviewed, and they carry the soundness. I found no new bug in 9 programs.

## `seq_region_step`

- hash: beaae205a6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Determines whether `iv` has a unique, constant positive step (`0 < step <= 0x10000000`) executed once per trip inside `[rs, re]`, writing `*out_step` and returning 1 on success or 0 on failure.

**Needs.**
1. Every instruction in `[rs, re]` that writes `iv` (directly or through a pointer/alias/side-effect) is visited; at most one def exists, directly writing `iv` via `ADD`/`SUB` without barrel shift, 64-bit operands, or non-immediate `src2`.
2. If `src1` is a copy `T <- iv` (`src != iv`), `T` has exactly one definition (`ASSIGN`, `j < step_idx`) and no other defs or aliasing pointer writes in `[rs, re]`, and `T <- iv` itself executes on every trip before `step_idx` without being skipped by any forward branch.
3. `step` fits in `(0, 0x10000000]` and `iv` arithmetic matches 32-bit non-wrapping semantics used by `compute_trip_count`.
4. `step_idx` executes once per trip: no forward branch in `[rs, re]` jumps over `step_idx`, at most one backward branch (`JUMP`/`JUMPIF`) spans `step_idx`, and no `asm goto` / `IJUMP` / `SWITCH_TABLE` inside `[rs, re]` skips or repeats `step_idx`.

**Checked by.**
1. `seq_guard_elim.c`: lines 198-218 (`seq_dest_is_direct`, `step_idx >= 0`, `ADD`/`SUB`, `!tcc_ir_barrel_shift_at`, `!irop_is_64bit`, `irop_is_immediate(s2)`).
2. `seq_guard_elim.c`: lines 219-240 check `copy_defs == 1 && other_defs == 0` for `ASSIGN` `j < i`; **NOTHING** checks that `T` is non-escaping (`seq_vreg_escapes` only runs on `lp.iv`) or that a forward branch does not skip `j` (`lines 264-267` check only `step_idx`, not `j`).
3. `seq_guard_elim.c`: lines 241-246 (`step <= 0 || step > 0x10000000`); narrow `uint8_t`/`int8_t`/`uint16_t`/`int16_t` IV updates emit `UBFX`/`SBFX` into `iv` and are rejected at line 211.
4. `seq_guard_elim.c`: lines 258-271 (forward/backward `seq_branch_target` checks) plus caller `seq_region_closed` (`seq_guard_elim.c:278-303`); **NOTHING** for `asm goto` inside `[rs, re]` (covered by `docs/bugs/loop-guard-elim-ignores-computed-goto-into-loop.md` missing condition on `asm goto` into loop region).

**Tried.**  `p03_seq_step_cond_copy.c`, `p04_seq_step_addrtaken_copy.c`, `p05_seq_step_u8_wrap.c`, `p12_unroll_table_loads.c`, `p27_seq_step_sub_and_edges.c`, `p31_seq_step_sub_cond.c` (49/59 lines ran, all `same`; user C copies `t = i;` emit `LOAD` rather than `ASSIGN`, so `copy_defs` in condition 2 only matched compiler `i++` `TEMP` copies placed adjacent to `step_idx`).

**Open.**  Condition 2 (`copy_idx` skipped by a branch or aliasing write to `T`) remains latent for `TEMP`s if an upstream pass ever splits `T <- iv` across a branch before `ssa:loop_guard_elim`.
