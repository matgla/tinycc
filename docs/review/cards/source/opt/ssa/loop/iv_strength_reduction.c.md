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
