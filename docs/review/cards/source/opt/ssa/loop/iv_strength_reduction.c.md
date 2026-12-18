# source/opt/ssa/loop/iv_strength_reduction.c

## `ssa_opt_iv_strength_reduction`

- hash: 5f8e9fa2c7
- status: draft
- report: ivsr-register-limit-early-exit.md, ivsr-param-limit-addrtaken-skipped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Driver: while a flat back edge exists, rebuilds the CFG, picks one loop header (innermost first, then outer) and calls iv_strength_reduction_core on that loop's contiguous span; repeats up to SSA_IVSR_MAX_PASSES and returns the number of transforms.

**Needs.**
1. The CFG, dominators and header marks are rebuilt from the current IR on every pass (no stale indices after a transform).
2. Only natural loops with a single contiguous entry span are handed to the core (not loops a computed goto can enter, not non-contiguous loops).
3. The span passed (start, end, header, preheader) matches the loop's actual member blocks.
4. At most one transform per CFG; the core's changes cannot invalidate `member`/`scratch` for a second header.
5. The inner-loop transform is valid when its preheader init lands in a parent loop (re-run per outer iteration).
6. The core's own rewrite is correct (register limit with early exit/wrap, address-taken limit, limit written in the loop, counter live-out, narrow counter, step, signedness). Decided in iv_strength_reduction_core, not in this function.
7. The temporary buffers and the loop struct are freed on every path (no leak/double free).

**Checked by.**
1. ssa/loop/iv_strength_reduction.c:59 (cfg built inside the pass loop), 64.
2. ssa/loop/iv_strength_reduction.c:68 lcs_mark_headers (label-block loops dropped), loop_cand.c: lcs_cand_span at line 22.
3. loop_cand.c: lcs_cand_span (not read in detail).
4. ssa/loop/iv_strength_reduction.c:89-90, 104 (`!changed` ends both loops).
5. iv_strength_reduction_core insert guard (not read; only claimed by the comment at 80-83).
6. NOTHING in this function. Known gaps: ivsr-register-limit-early-exit.md, ivsr-param-limit-addrtaken-skipped.md.
7. Lines 110-114 and 46; the early `break` at 60-62 frees only the cfg, which is correct as no buffers exist yet.

**Tried.**
6. 16 programs in out/ (a1-a4, b1-b4: nested loops, step 2/3/7, down-counting, `!=` and `<=` limits, do-while, narrow short/char counters, limit changed through a global/pointer/in the body, counter live-out, early return/break, struct strides, 2D arrays, volatile, size_t counter, 2*i+1 indexes): all "same", no miscompile.

**Open.**  Weak: the driver is thin and the judge counts only its own lines; the real logic is in iv_strength_reduction_core (flat/loop/iv_strength_reduction.c, 313+ lines), lcs_cand_span and fie_collect_members, which I did not read. Programs did not confirm the core transformed each loop (only that the driver reached line 105 in some). Line ranges not reviewed: all of those helpers. The early-exit programs deliberately avoided the known register-limit wrap.

## `ivsr_try_candidate`

- hash: 7b7bbc2603
- status: draft
- report: ivsr-param-limit-addrtaken-skipped.md, ivsr-register-limit-early-exit.md, iv-init-ignores-switch-and-asm-goto-entry.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Builds a single-loop `IRLoop` from `lcs_cand_span` (including `[eff_start..eff_end]` in `body_instrs`) and delegates strength reduction and IV elimination to `iv_strength_reduction_core`.

**Needs.**
1. `ir`, `cfg`, `member`, `scratch` are valid; `sp.start..sp.end` is a contiguous single-entry loop dominated by `header_b` with no `label_block`.
2. `sp.preheader + 1` is reached on every entry to `header_b` (`header_b` has a single out-of-loop predecessor, no `SWITCH_TABLE` or `asm goto` bypasses `sp.preheader`, and inserting at `preheader + 1` does not clobber flags between a guard `CMP` and `JUMPIF`).
3. `find_induction_vars_ex`, `sr_div_value_stays_in_regs`, and `try_eliminate_iv_counter` reject invalid/escaping/early-exit/addrtaken limits and bases.

**Checked by.**
1. `loop_cand.c: lcs_cand_span` (lines 129–173) and `iv_strength_reduction.c: ssa_opt_iv_strength_reduction` (lines 66–112).
2. `iv_analysis.c: find_induction_vars_ex` checks `JUMP`/`JUMPIF` bypass (`init_bypassed`, lines 127–140), NOT `SWITCH_TABLE`/`asm goto` (`iv-init-ignores-switch-and-asm-goto-entry.md`); `transform_derived_iv` inserts only `ASSIGN`/`ADD` at `preheader + 1` (lines 414–438).
3. `flat/loop/iv_strength_reduction.c` (open reports `ivsr-param-limit-addrtaken-skipped.md`, `ivsr-register-limit-early-exit.md`).

**Tried.**  `t05_ivsr_member_before_hdr.c`, `t10_ivsr_before_hdr_preheader.c`, `t15_loop_nest_cmp.c`, `t20_ivsr_init_offset.c` (`same`, 24/24 lines of `ivsr_try_candidate` covered).

**Open.**  Open reports `ivsr-param-limit-addrtaken-skipped.md`, `ivsr-register-limit-early-exit.md`, and `iv-init-ignores-switch-and-asm-goto-entry.md` in callees.
