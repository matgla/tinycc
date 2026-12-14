# source/opt/ssa/loop/loop_cand.c

## `fie_cand_cmp`

- hash: bb326e9d70
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Orders back-edge candidates by span size, then by header block.

**Needs.**  none beyond the types (sizes and block indices are small non-negative ints; equal keys are harmless).

**Checked by.**  NOTHING (not needed).

**Tried.**  Nothing.

**Open.**  nothing.

## `fie_collect_cands`

- hash: 7cff377c0d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns every edge latch->header with header dominating latch and no label block in the loop, smallest span first.

**Needs.**
1. `h` is a valid block index (lines 33-34 check; also the predicate answers "no" safely).
2. The header dominates the latch (line 35, `tcc_ir_cfg_dominates`), so `fie_collect_members` cannot escape.
3. No computed-goto entry in the loop (line 35, `tcc_ir_cfg_loop_has_label_block`).
4. The result is sorted by size; the caller tries smallest first.
5. No candidate is dropped (cap = num_blocks).

**Checked by.**
1. line 33
2. line 35
3. line 35
4. line 44 (`tcc_qsort`); a tie on size and header leaves the latch order to qsort, harmless
5. NOTHING

**Tried.**  (5) The array holds one entry per block, but a block with several back-edge successors (a switch, a two-way `continue`) can add more than one. Reaching the cap only drops the largest candidates, which are tried last anyway: a lost optimisation, never a wrong rewrite. Not judged, read only.

**Open.**  Line 34 (out-of-range successor) never ran in any program.

## `fie_entry_pred`

- hash: 299406ca53
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For a header with exactly two predecessors, returns the one that is not the latch and is outside the loop, else -1.

**Needs.**
1. `member` is a valid num_blocks array for the function (indexed at line 62 with a pred index).
2. Both predecessors equal to the latch (two edges from one block) are refused.
3. The returned block is outside the loop.

**Checked by.**
1. `first_iter_exit.c: fie_try_candidate`, `ptr_iv_exit_subst.c: piv_try_candidate` (both pass the array `fie_collect_members` just filled)
2. lines 57-60: the second occurrence becomes `entry_pred` and line 62 refuses it as a member
3. line 62 (`member[entry_pred]`)

**Tried.**  Nothing.

**Open.**  The returned predecessor is only "outside the loop"; whether the code before the header was executed on the entering path is left to the callers. `first_iter_exit.c` checks it starts at 0, `ptr_iv_exit_subst.c` checks `instr_to_block[preheader] == entry_pred`. `lcs_cand_span` does neither (see there).

## `fie_collect_members`

- hash: 2864e057ce
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks in `member` the header and every block that reaches the latch without passing the header.

**Needs.**
1. The header dominates the latch (otherwise blocks above the header are swept in). Only an over-approximation.
2. `member` and the CFG are consistent, num_blocks bytes.
3. The stack cannot overflow.
4. A block reached from outside the loop by a computed goto, asm goto or switch is not counted as an entry: `member` then holds that outside block, and the caller must refuse.

**Checked by.**
1. `first_iter_exit.c`, `ptr_iv_exit_subst.c`: candidates come from `fie_collect_cands` (dominance verified); `lcs_collect_header_members` line 100
2. callers (num_blocks arrays)
3. line 84: a block is pushed only when first marked, so at most num_blocks pushes
4. NOTHING in this function; both callers loop over member blocks and refuse any pred outside; `lcs_cand_span` lines 152-158 refuse non-member instructions and members not dominated by the header

**Tried.**  (4) p6_shapes.c: a two-latch loop (`continue`). Same. A hidden entry lands in `member` as a block no member... the header does not dominate, so `lcs_cand_span` returns 0 and the two `fie` callers see a non-member pred. Read only beyond that.

**Open.**  nothing.

## `lcs_collect_header_members`

- hash: e6a6a3375c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks the union of the natural-loop bodies of every back edge into `header_b`.

**Needs.**
1. `header_b` is a valid block and the header is not entered from a hidden target (an asm goto target is a CFG edge, a computed-goto label is handled by `lcs_mark_headers`).
2. `scratch` is a separate num_blocks buffer from `member` (line 102 would otherwise keep every scratch block).
3. Only back edges are used (preds the header dominates).

**Checked by.**
1. callers: `is_header[h]` non-zero (`lcs_run_outermost`, `lcs_run_leaf`, `iv_strength_reduction.c`)
2. all callers pass two distinct buffers (`loop_cand.c: lcs_run_outermost`, `lcs_run_leaf`; `iv_strength_reduction.c`, `loop_unroll.c`)
3. line 100

**Tried.**  p6_shapes.c (nested loops, two sequential loops, two-latch loop), p8_label_header.c (computed goto): same.

**Open.**  The value 0 (not a header) after line 125 of `lcs_mark_headers` is relied on by every caller; none re-checks for label blocks.

## `lcs_mark_headers`

- hash: e63079919a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Sets `is_header[h]` = 1 for each block with a dominating back edge, and drops every header whose loop holds a computed-goto label.

**Needs.**
1. `is_header` is a zeroed num_blocks array.
2. A header with two latches, one clean and one through a label block, ends as refused: value 2 must win over 1 whatever the order of the edges.
3. `label_block` is set for a block exactly when `tcc_ir_cfg_loop_has_label_block` can see it (both read `cfg->label_block`).
4. Value 2 must be cleared only when `label_block` exists, and all 2s at once.

**Checked by.**
1. callers (`tcc_mallocz`)
2. line 119: a 2 stays 2 (the branch keeps the old value), and a 1 is replaced by a later 2
3. `cfg.c: tcc_ir_cfg_build` lines 328-332 and `tcc_ir_cfg_loop_has_label_block` line 139: same array, NULL means no computed goto
4. lines 122-125

**Tried.**  p8_label_header.c ran all 13 lines (two loops under a computed goto): same. Lines 123-125 did not run in p1, p2, p6, p7.

**Open.**  Only a computed goto clears a header. An `asm goto` into a loop is an ordinary CFG edge, so the entered body block becomes a member that is not dominated by the header, and `lcs_cand_span` refuses on line 158; the two mid-exit unrollers state their own entry checks. Not run.

## `lcs_cand_span`

- hash: d9a1e40286
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 with the contiguous instruction span, header index and preheader of the single-entry loop headed at `header_b`, when the span is short enough.

**Needs.**
1. Every non-NOP instruction in the span belongs to a member block.
2. Every member block is dominated by the header (so no block entered from outside is in the set).
3. The span bound.
4. No computed-goto entry (label block in the loop).
5. `out->preheader` lies on the path that enters the header: the instruction before the loop is the end of the header's out-of-loop predecessor, or a JUMP/JUMPIF whose fall-through enters it.
6. The header is the only entry to the span (no edge from after the loop or from an enclosing cycle).

**Checked by.**
1. lines 149-155
2. lines 156-159
3. lines 146-147
4. `lcs_mark_headers` (the header was not offered)
5. NOTHING. Lines 162-167 skip any run of JUMP/JUMPIF backwards without asking which block they end.
6. NOTHING here; left to `fn`

**Tried.**  (5) p1_preheader_sibling.c: `if (c) { i = 0; goto M; }` right before a counter loop, so the preheader is `i = 0` in the then-arm while the loop is entered by the else path. p2_preheader_sibling_unroll.c, p3_preheader_sibling_ivsr.c, p4 (dump only, same source as p7), p7_preheader_skipped_block.c: `if (c) goto L; i = 2; goto E; L: for (i = 1; ...)`, preheader `i = 2` in a block that never reaches the loop. All same: the unroller found `i = 1`, `dtz` needs an ADD on the counter (a parameter is incremented through a temp), `iv_strength_reduction` did not fire on either shape. The gap is real (the same walk in `ptr_iv_exit_subst.c` line 520 adds `instr_to_block[preheader] == entry_pred`) but no consumer was shown to trust it. (6) is `lcs-entry-state-ignores-cycle-around-loop` for `loop_const_sim`; the other `fn`s were not attacked.

**Open.**  Whether `dtz_try_region` or the late unroller can be made to take an init from a skipped block; the rotated-loop case the skip was written for (preheader JUMP over the latch code) was not run on its own.

## `lcs_run_outermost`

- hash: 272ad1d3df
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Per pass, offers each loop header that contains no other header to `fn`, until `fn` reports nothing or `max_passes`.

**Needs.**
1. `member`, `scratch`, `inner` are num_blocks buffers, `inner` zeroed.
2. A header is "inner" iff some other header's loop holds it. A loop polluted by a hidden entry (see `fie_collect_members` 4) may mark another header inner for nothing.
3. The CFG stays valid for the remaining headers after `fn` fires (stop_first = 0 for dtz, dtc, loop_const_sim): `fn` must not insert or remove instructions.
4. `fn` leaves the CFG consistent, or the pass ends.
5. Memory is freed on every path.

**Checked by.**
1. lines 194, 197-202
2. lines 208-211: same `member` set `fn` receives; over-marking only skips a candidate
3. NOTHING here: left to `fn`
4. line 229: loop ends when nothing fired, but a fired `fn` continues to the next header with the same `cfg`
5. lines 222-226, 188

**Tried.**  (3) p6_shapes.c: two sequential constant loops in one function, both folded by `loop_const_sim` in one pass (lines 206-219 ran): same. `lcs_fold_region` reuses NOP slots only. `dtz` rewrites in place. `dtc` not looked at.

**Open.**  Line 180 (empty function) never ran.

## `lcs_run_leaf`

- hash: 4d098b5a70
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Like `lcs_run_outermost`, but offers headers whose loop holds no other header (the innermost loops), and rebuilds the CFG each pass.

**Needs.**
1. `member`, `scratch` are num_blocks buffers.
2. Same leaf test as `lcs_run_outermost`'s `inner` marking, so the two agree on which loops are leaves.
3. The CFG stays valid after `fn` fires: all callers pass stop_first = 1, so at most one fire per pass and then the CFG is rebuilt.

**Checked by.**
1. lines 259-260
2. lines 266-271 against lines 208-211: both call `lcs_collect_header_members` on a header and test `member[other header]`
3. callers `loop_unroll.c: ssa_opt_loop_unroll` (`unroll_inner_candidate`), `ssa_opt_loop_unroll_midexit` (`mx_try_candidate`): stop_first 1

**Tried.**  p6_shapes.c (nested loops): same. Lines 271-273 ran in p1 only (latch == header short body).

**Open.**  A loop with a hidden entry is a leaf for one run and "inner" for the other only through the same member set, so they agree; not run with `asm goto`.
