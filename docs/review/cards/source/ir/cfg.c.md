# source/ir/cfg.c

## `cfg_df_walk`

- hash: 42b458973f
- status: draft
- report: cfg-entry-loop-header-misses-phi.md
- by: Claude Opus 5.5, 2026-12-02
- kind: fact

**Says.**  DF(x) holds every block y such that x dominates a predecessor of y and does not strictly dominate y.

**Needs.**

1. Every edge into y is seen.
2. The climb from a predecessor stops at idom(y), where y = entry has none.

**Checked by.**

1. `preds`, without the caller's edge into block 0: NOTHING for a header in block 0.
2. `idom(0) == 0` stops one block early for block 0: NOTHING.

**Open.**  Blocks other than 0: the algorithm is the one of Cooper, Harvey and Kennedy.

## `tcc_ir_cfg_compute_dominators`

- hash: 83443dafe8
- status: draft
- report: none
- by: Claude Opus 5.5, 2026-12-03
- kind: fact

**Says.**  `idom`, `dom_tin` and `dom_tout` give the dominator tree of the blocks reachable from block 0: a dominates b when every path of
edges from block 0 to b goes through a. An unreachable block dominates nothing and is dominated by itself only.

**Needs.**

1. The edges are all the ways control can go.
2. `preds` is the mirror of `succs`.
3. The semidominators and the nearest common ancestors are computed right, the path compression included.
4. The scratch block is large enough for both uses.
5. Run again on a CFG whose edges changed, nothing of the first run stays.
6. An edge into block 0 changes nothing.
7. A caller does not use the tree after it has changed the code.

**Checked by.**

1. Not here: `cfg_build_edges`. JUMP, JUMPIF, SWITCH_TABLE, IJUMP (all labels), `asm goto`, calls that do not return. The default target of a switch
   table has no edge of its own (262 makes it a leader only): the range check jumps to it (`switch.c:207`) and it fills the holes (`switch.c:162`).
   The way from a `longjmp` back to its `setjmp` is no edge. It needs none for dominance: the landing is the point behind the `setjmp`,
   which had to be passed before.
2. `cfg_build_edges` fills both in one go.
3. 540-567, and the comparison under Tried.
4. 506: 9 * nb ints. First use: 7 arrays and the stack (2 ints each). Second use: `ccount`, `cstart` (nb + 1), `chld`, `stack`, 4 * nb + 1.
5. `dom_tin` and `dom_tout` are cleared for all blocks. `idom` and `rpo_number` of a block that has become unreachable: NOTHING clears them.
   Every caller read builds a new CFG; see Open.
6. 488: `idom(0) = 0`, and block 0 is never a `w` of the loops. The frontiers are another matter: `cfg_df_walk`.
7. The callers. Not reviewed here; licm-hoist-moves-label.md is such a fault.

**Tried.**

- 3, 2, 5: a scratch build that compares, after every run, `tcc_ir_cfg_dominates` for all pairs of blocks with reachability after removing a,
  `preds` with `succs`, and looks for an unreachable block with an `idom`. tests/ir_tests and gcc.c-torture/execute at -O1 and -O2, 5950 compilations,
  469858 runs, graphs of up to 400 blocks (larger ones are not compared): no difference.

**Open.**  Graphs over 400 blocks. 5: of the 30 callers not every one was read for a second run on the same CFG; the comparison found none. 7.

## `cfg_add_edge`

- hash: 584e09fad0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records one CFG edge `from -> to`: the counting pass (`fill == 0`) only bumps `num_succs`/`num_preds` to size `edge_store`, the filling pass stores `to` in the succ slice (unless already there) and `from` in the pred slice (always, duplicates too).

**Needs.**
1. `from` and `to` are block indices in `[0, num_blocks)`.
2. Every edge counted is also filled, in the same order, and none is filled that was not counted (slices are sized by the counts).
3. In the filling pass the succ slice of `from` has room for one more distinct successor (`num_succs` counted >= stored).
4. A duplicate successor means the same value on every path out of `from`, so dropping the duplicate succ while keeping the duplicate pred loses nothing.
5. Consumers that count with preds and decrement with succs (Kahn in `tcc_ir_cfg_has_cycle`) see the same multiplicity.

**Checked by.**
1. `cfg_build_edges`: `target < n` then `cfg->instr_to_block[target]` (cfg.c: cfg_build_edges); `b + 1 < num_blocks`; `lbl[]` from `tcc_ir_cfg_build`. NOT bounded inside the function.
2. `tcc_ir_cfg_build`: the same `cfg_build_edges(ir, cfg, fill, lbl, nlbl)` call with identical arguments for `fill` 0 and 1, nothing changes the IR in between.
3. `tcc_ir_cfg_build`: slices carved from the counting pass, `num_succs` reset to 0 before filling; `to` is always in range if 1 holds.
4. The callers: JUMPIF / INLINE_ASM make a duplicate only when the jump target is the fall-through block; IJUMP's label list is deduplicated in `tcc_ir_cfg_build` (`label_block[b]` test); SWITCH_TABLE is deduplicated by `seen[]` in `cfg_build_edges` and bypasses this function.
5. `tcc_ir_cfg_has_cycle` lines 204 and 213 both iterate `num_succs` (the stored, deduplicated ones).

**Tried.**  1: nothing (a jump to an index whose block was not created would need a stale target). 4: `out/p6_reassoc_labels.c` (two adjacent computed-goto labels `A: B:` in a loop, `continue` in a loop), `out/p7_asmgoto_dup.c` (`asm goto("b %l0")` whose label is the fall-through block): same. Line 42 (duplicate successor) ran in none of them: the callers deduplicate upstream, so the branch is only a guard.

**Open.**  The duplicate-successor branch (line 42) was never executed; no caller was found that reaches it.

## `tcc_ir_cfg_instr_ends_flow`

- hash: 7ccdd8ce54
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 for a TRAP and for a FUNCCALL whose callee `tcc_ir_callee_is_noreturn` proves noreturn; `tcc_ir_cfg_build` then makes the next instruction a leader and `cfg_build_edges` gives the block no fall-through successor.

**Needs.**
1. A TRAP never returns (so no successor is right).
2. A callee reported noreturn truly never returns: declared noreturn, or an undefined library helper named abort/exit/_Exit/quick_exit.
3. The instruction this answers for is the last of its block (the edge builder looks only at the last instruction).
4. The answer is the same at leader-marking time (line 270) and at edge-building time (line 126): the callee symbol is not retargeted in between.
5. A function whose last block ends in a noreturn call (no RETURN) is still emittable.

**Checked by.**
1. The generator of TRAP (not in this file).
2. `tcc_ir_callee_is_noreturn` (dce.c): `f.func_noreturn`, or undefined symbol and `ir_opt_sym_is_library_helper` and name in the list. The definition of the callee is the program's responsibility (returning from a noreturn function is undefined behaviour).
3. `tcc_ir_cfg_build` line 266-274: a block-ending instruction sets `is_leader[i + 1]`.
4. Nothing between the two uses: one build, the IR is not edited. (by construction)
5. Codegen (not in this file): NOTHING.

**Tried.**  2: `out/p2a_local_exit.c` (a `static void exit(int)` and a defined `quick_exit` that both return, called in a loop): same, they keep their fall-through. `out/p2b_noreturn_ptr.c` (call through a noreturn-typed function pointer to a static `die`): same. 5: `out/p1_exit_loop.c` (`exit` before a `switch` in a loop, `abort` in a case), `out/p5_addr_trap.c` (`__builtin_trap` and `exit` inside a loop around an address-reassociation group), `out/p6_reassoc_labels.c` (`exit` in a loop whose body starts a reassoc group): same.

**Open.**  Line 55 (TRAP) ran only in `p5_addr_trap.c`; a TRAP that is the latch of a loop (no back edge after it) was not tried. The list of library names in `tcc_ir_callee_is_noreturn` with `-nostdlib` was not looked at.

## `tcc_ir_cfg_loop_has_label_block`

- hash: c0f2b57478
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when the header or the latch is a computed-goto label block, or when any block that reaches the latch without passing the header is one; loop_cand then drops the loop candidate.

**Needs.**
1. `header_b`, `latch_b` are in `[0, num_blocks)` (the `label_block` lookups at line 141).
2. `cfg->label_block[b]` is set for every block a computed goto can enter, and only then; `label_block == NULL` means no IJUMP in the function.
3. The pred walk visits exactly the blocks that can reach the latch without passing the header: preds are complete, `seen[header_b]` stops the walk there, and every pushed block fits the stack (`num_blocks` ints).
4. A label block that is only reached through the header is harmless (the caller's own header check covers it).
5. `cfg->preds` entries are block indices (negative ones are skipped at line 153).

**Checked by.**
1. loop_cand.c: `tcc_ir_cfg_loop_has_label_block` callers test `h` against `num_blocks` and take `b` from the block loop; the other caller (loop_rotate.c) was not read.
2. `tcc_ir_cfg_build`: `label_block` allocated and set only under `has_ijump`, for every label whose `label_pos` is in `[0, n)`; a label position is itself a leader under `has_ijump`.
3. `tcc_ir_cfg_build` / `cfg_build_edges` for the preds (hidden entries: an `asm goto` or switch target inside the loop is a listed pred, a computed goto is a label block). Lines 147 and 157: each block is marked before being pushed, pushed once.
4. Line 141 (header) and the walk start at `latch_b` with `seen[header_b] = 1` (line 147).
5. Line 153.

**Tried.**  `out/p3_cgoto_loop.c` (computed goto to a label in the body of a `for` loop, and to a label in the body of a nested inner loop, both from outside the loop), `out/p6_reassoc_labels.c`: same; 18 of 20 lines ran. Not 142 (latch is a label block) nor 154.

**Open.**  A label block as the latch itself (line 142) and a computed goto that enters an `asm goto`/switch block were not exercised. The loop_rotate caller's use of the answer was not read.

## `tcc_ir_cfg_flat_has_backedge`

- hash: 629fbbefa3
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when the flat instruction list has an `asm goto` to an instruction at or before itself, a JUMP/JUMPIF to an earlier instruction or itself, or any IJUMP/SWITCH_TABLE/SWITCH_LOAD; the loop passes (bounds_iv, loop_guard_elim) run only then.

**Needs.**  none beyond the types: a cycle in instruction order needs a backward edge, and the three indirect ops make the answer 1 without looking.

**Checked by.**  Lines 172, 178, 175.

**Tried.**  `out/p4_selfloop_cont.c` (self-loop `for(;;)`, `continue`, a backward `goto`), `out/p7_asmgoto_dup.c`, `out/p6_reassoc_labels.c`: same. A wrong 0 would need a cycle with no backward edge in instruction order, which the flat order cannot hold; a wrong 1 only costs a pass.

**Open.**  Lines 171-175 (`asm goto` back edge, IJUMP) ran only in p6/p7, SWITCH_LOAD never.

## `tcc_ir_cfg_has_cycle`

- hash: ef3d8084dd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when the function's CFG has a cycle (Kahn's peel over the succ edges after `tcc_ir_cfg_build`), 0 when the flat scan sees no back edge or no indirect op; `function.c` inlines a small leaf/wrapper body straight-line only when it is 0.

**Needs.**
1. If the flat scan returns 0 there is no cycle (so the early 0 is right).
2. Any cycle with a back edge and no indirect op is found by the peel: the CFG built here has every edge of the function.
3. A block that is its own successor is a cycle (indegree never reaches 0).
4. `cfg_build` failing (`NULL`) yields 0; the caller must not then inline a cyclic body.
5. `IRCycleSequence_init` returning 0 (allocation failure) yields `has_cycle = 1`, the safe answer.

**Checked by.**
1. `tcc_ir_cfg_flat_has_backedge` (above).
2. `tcc_ir_cfg_build` / `cfg_build_edges`: hidden entries (asm goto, switch table, computed goto) are all successors; `goto *` and switches return 1 at line 191 before the peel anyway.
3. Line 205 then 215: `--indegree` of the block itself leaves it at 0 only if another succ also reaches it; a pure self-loop keeps indegree 1. NOT tested by a line; the loop `tail != num_blocks` (219) reports it.
4. Lines 196-197; the caller `ir_body_is_acyclic_leaf` / `ir_body_is_acyclic_wrapper` (function.c) then treat the body as acyclic. NOTHING on their side.
5. Lines 198-199, 219.

**Tried.**  `out/p4_selfloop_cont.c` (a self-loop function, a loop with `continue`, and an acyclic `if/goto` chain that is a leaf): 29 of 31 lines ran, same. `out/p6_reassoc_labels.c`: same.

**Open.**  Lines 192 and 197 did not run (SWITCH_LOAD/second indirect op, `cfg == NULL`). The cost of inlining a wrongly-acyclic body was not measured.

## `tcc_ir_cfg_note_insert`

- hash: 86b2d9d80d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  After an instruction was inserted at flat index `pos`, shifts every block's `start_idx`/`end_idx` at or past `pos` by one, grows `instr_to_block` by one and gives the new index the block of `pos - 1`.

**Needs.**
1. `cfg` was built from the same IR the caller just edited, and `cfg->num_instrs` equals the IR's length before the insertion.
2. `0 < pos <= num_instrs` (the `m[pos - 1]` read and the block lookup).
3. `instr_to_block` has `num_instrs` valid entries and may be reallocated with `tcc_hot_realloc` (no other holder of the pointer).
4. Edges, `label_block`, dominators and RPO stay valid: the inserted instruction is not a branch, and the block of `pos - 1` ends at `pos` or later (its `end_idx` is shifted, so the new instruction lies in it).
5. `label_pos` of the IR is shifted by the same amount, so a label at `pos` still denotes the block that now starts with the new instruction (or the old leader).

**Checked by.**
1. addr_reassoc.c: the two callers build/fetch `cfg` and call `tcc_ir_cfg_note_insert` right after `insert_instr_at` at the same `pos`; the CFG is rebuilt per pass (not read further).
2. Line 363.
3. `tcc_ir_cfg_build` allocates `instr_to_block` of `num_instrs`; line 373.
4. Lines 368-371: `>= pos` shifts both ends; the inserted op is ADD/SUB (addr_reassoc), never a branch. The block ending at `pos` (a jump or trap at `pos - 1`) gets `end_idx = pos + 1`: the new instruction is appended to that block, which is where it executes.
5. frame.c:399 (`insert_instr_at` shifts `label_pos[.. + 1] >= before_idx`).

**Tried.**  `out/p6_reassoc_labels.c` (the reassoc group is the first instruction of a loop body that is a jump target, with an `exit` in the loop): 13 of 14 lines ran, same.

**Open.**  Line 364 (out-of-range `pos`) did not run. When the block before `pos` ends in a noreturn call or trap, the new instruction lands in a block with no successor and becomes unreachable: the caller never inserts there (addr_reassoc groups loads), but nothing checks it.

## `tcc_ir_cfg_free`

- hash: ccae51ebcb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Frees every array of the CFG and the CFG itself; a NULL pointer is ignored.

**Needs.**  none beyond the types (every member is either NULL or from `tcc_malloc`/`tcc_hot_malloc`, the blocks' `succs`/`preds` point into `edge_store` and are not freed separately).

**Checked by.**  `tcc_ir_cfg_build` (allocation), lines 382-383 for NULL.

**Tried.**  Ran in every program (13 of 13 lines); nothing to break.

**Open.**  nothing

## `tcc_ir_cfg_compute_rpo`

- hash: 71f3a70d4d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Computes a reverse postorder of the blocks reachable from block 0 over the successor edges (explicit-stack DFS) into `rpo_order`/`rpo_count`, and numbers each visited block in `rpo_number`; unreachable blocks keep `-1`.

**Needs.**
1. `num_blocks > 0` (block 0 is read).
2. Successor indices are in `[0, nb)` or ignored (line 429).
3. The explicit stack holds at most one frame per block (a block is pushed only when first visited).
4. `postorder` holds at most `nb` entries (one per popped frame).
5. `rpo_number` of a block not visited stays `-1` and consumers treat it so (a caller that rebuilt the CFG and left stale numbers).
6. A caller that recomputes RPO after dominators were computed leaves `dom_tin`/`dom_tout` valid (they do not depend on RPO).

**Checked by.**
1. Line 405.
2. Line 429.
3. Line 430 before the push at 431.
4. One push, one pop, one write per block.
5. `tcc_ir_cfg_build` sets `rpo_number = -1` at build; this function does not reset it for unvisited blocks: a CFG on which it runs twice after an edge change keeps the old numbers. NOTHING.
6. `tcc_ir_cfg_compute_dominators` calls this first and then stamps the tree: the order is the caller's.

**Tried.**  `out/p3_cgoto_loop.c` (computed goto makes every label block a successor of the IJUMP block), `out/p4_selfloop_cont.c`: 34 of 36 lines, same.

**Open.**  Lines 403 and 406 did not run (NULL CFG, empty CFG). Stale `rpo_number` on an unreachable block of a reused CFG was not exercised.

## `cfg_snca_eval`

- hash: 4c98066edd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Semidominator-path EVAL of the Lengauer-Tarjan forest with iterative path compression: returns the vertex of minimum `semi` on the ancestor path of `v` excluding the root, or `v` itself when `v` is not linked.

**Needs.**
1. `ancestor[root] < 0` always (the walk at line 465 stops there).
2. `v` is in `[0, np)` and `stk` has room for `np` ints.
3. `semi`/`label` are indexed by preorder and `label[x]` is final for every `x` on the path after compression (the top-down unwind).
4. Callers process vertices in decreasing preorder and link `w` only after evaluating its preds, so an unlinked pred has `semi == own preorder`.

**Checked by.**
1. `tcc_ir_cfg_compute_dominators`: `ancestor[i] = -1` for all i, `ancestor[w] = parent[w]` only for `w >= 1`, root never linked.
2. The caller passes `pre[p]` with `pre[p] >= 0` and `np < nb`; `estk` is `nb` ints.
3. Lines 470-476: each `x` merges with an ancestor already compressed (the path is walked from the root side).
4. The caller's loop `for (w = np - 1; w >= 1; w--)` with `ancestor[w] = parent[w]` after the pred sweep.

**Tried.**  14 of 14 lines ran in every program with a loop (p3, p4, p5, p6): same. Dominators built over nested loops, a computed-goto fan-in and an `asm goto` were compared only through the final output.

**Open.**  The result was never compared against a reference dominator computation; only its consequences in the programs above were.

## `tcc_ir_cfg_dominates`

- hash: b97f271d7a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether block `a` dominates block `b`: by dominator-tree preorder/postorder stamps when `dom_tin` exists, else by walking the `idom` chain of `b`.

**Needs.**
1. Out-of-range or negative indices answer 0.
2. `a == b` answers 1 (a block dominates itself, also an unreachable one).
3. With stamps: `dom_tin`/`dom_tout` are current for the CFG's edges (built by `tcc_ir_cfg_compute_dominators` after the last edge change), and an unreachable block (`tin < 0`) dominates nothing except itself.
4. Without stamps: `idom` is current, `idom[0] == 0` or `-1` terminates the walk, and an unreachable block's chain (`-1`) ends the loop with 0.
5. `dom_dfs_count == num_blocks` so the stamp path covers every valid index.

**Checked by.**
1. Line 627.
2. Line 629.
3. Staleness: NOTHING in this file; `tcc_ir_cfg_note_insert` changes no edge, any other pass that edits edges must recompute.
4. Lines 639-641 (`b == idom[b]` stops at the root or at a self-rooted block), `-1` ends the `while (b >= 0)`.
5. `tcc_ir_cfg_compute_dominators` sets `dom_dfs_count = nb`.

**Tried.**  3: `out/p6_reassoc_labels.c` (insertions with `tcc_ir_cfg_note_insert` in a loop that is a computed-goto target, followed by passes using dominance): same. 4: the stamp-less walk (lines 636-643) ran in no program: every caller computes dominators first.

**Open.**  The `idom`-walk path (lines 636-643) has no caller that reaches it in the programs tried; whether any pass changes edges under a live CFG with stamps was not looked at.

## `tcc_ir_cfg_compute_dom_frontiers`

- hash: 3f875c1157
- status: draft
- report: cfg-entry-loop-header-misses-phi.md, ternary-false-arm-assignment-clobbered.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Fills each block's dominator-tree children and dominance frontier from the CFG's preds and idoms.

**Needs.**
1. `idom` is the true immediate dominator of every reachable block and -1 for unreachable ones.
2. `preds` holds every way control enters a block, including the function entry for block 0.
3. A block's frontier includes block 0 when block 0 is a loop header.
4. Every reachable block but the entry is a dom child of its idom, exactly once.
5. The early break at an already-recorded runner drops no frontier entry.
6. The counting and filling walks record the same entries, so no slice overflows.
7. Unreachable blocks and unreachable preds contribute nothing.
8. `num_df` and `num_dom_children` (int16 in the small build) do not overflow.
9. A second call leaves no stale slices or counts.

**Checked by.**
1. cfg.c: tcc_ir_cfg_compute_dominators; idom = -1 set in tcc_ir_cfg_build.
2. NOTHING for the entry edge (open report). IJUMP, asm goto and setjmp functions are refused by ssa.c:159-164.
3. NOTHING (line 672 stops before block 0; open report).
4. Lines 705-726.
5. Line 673: ascending `b`, and the earlier walk for the same `b` went on to idom(b).
6. Lines 658-659 reset the memo, line 740 resets num_df; same loop both times.
7. Lines 665 and 669.
8. One entry per (runner, b), so at most num_blocks; tcc_ir_cfg_build refuses nb > TCC_IR_MAX_BLOCKS.
9. Lines 696-701.

**Tried.**  2 and 3 have the report, so not attacked. Irreducible gotos (out/a.c), switch with shared and
fall-through cases (out/b.c), nested loops with break/continue/goto out and a self-loop (out/c.c), conditional
expressions (out/g.c, i.c, j.c, k.c): all "same", 40 of 41 lines ran. These attack 4-7 and do not prove them.

**Open.**
- New front-end bug met on the way: ternary-false-arm-assignment-clobbered.md (not in this function); out/d.c, e.c, f.c, h.c (o0) are all that bug.
- `num_preds` is counted per switch-table entry (cfg_build_edges); whether it can exceed int16 in the small build
  was not checked.
- Functions near the block limit (size of `total`) were not tested.

## `tcc_ir_cfg_build`

- hash: 80ab369db6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Partitions `ir` into basic blocks (`IRBasicBlock`) and builds all `succs`/`preds` edges and `label_block` marks into a new `IRCFG`.

**Needs.**
1. Empty IR (`n == 0`) returns `NULL`; block count and instruction count fit within `TCC_IR_MAX_BLOCKS` and `TCC_IR_ORIG_INDEX_MAX`.
2. Every branch target (`JUMP`, `JUMPIF`, `INLINE_ASM` goto labels, `SWITCH_TABLE` case and default targets, and `ir->label_pos` entries when `has_ijump`) and every instruction after a block-ending op (`JUMP`, `JUMPIF`, `RETURN*`, `IJUMP`, `SWITCH_TABLE`, `asm goto`, `tcc_ir_cfg_instr_ends_flow`) starts a new block (`is_leader`).
3. When `has_ijump` is set, `ir->label_pos[IR_LABEL_WORDS * k + 1]` holds up-to-date instruction indices for every label whose address was taken, and `lbl[]` lists each distinct label block once.
4. `!fill` edge counts match `fill` edge writes in `cfg_build_edges`.

**Checked by.**
1. Lines 227-229, 294-295 (`tcc_error`).
2. Lines 235-286 (`is_leader` scan, paired with `cfg_build_edges`).
3. Lines 281-286, 321-334 (`cfg->label_block` deduplicates `lbl[]`); NOTHING ensures `tcc_ir_label_sync` was called before reading `ir->label_pos[...+1]` directly (callers / pass remaps via `tcc_ir_frame_scope_insert`/`remap` must keep it current).
4. Lines 337-355 (`cfg_build_edges` pass 0 and pass 1).

**Tried.**  `out/t07_cfg_edges.c`, `out/t10_cross_jump_rm_cjl.c`, `out/t12_switch_table_cfg.c` (`same`, covering 84 of 95 lines in `t07` plus lines 254-263 in `t10`/`t12`).

**Open.**  Nothing.

## `cfg_build_edges`

- hash: 31dfc59cee
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Counts (`!fill`) or populates (`fill`) every basic block's `succs` and `preds` arrays in `cfg` from `ir` and the computed-goto label block list `lbl[0..nlbl)`.

**Needs.**
1. Every `cfg->blocks[b]` has `start_idx`/`end_idx` set and `cfg->instr_to_block[0..n-1]` mapped, with `succs`/`preds` slices allocated from the exact `!fill` pass counts.
2. Every `JUMP`, `JUMPIF`, `INLINE_ASM` goto label, `SWITCH_TABLE` target, and `IJUMP` target (`lbl[]`) adds a valid successor/predecessor edge (`0 <= target < n`) and does not add a spurious fall-through after a terminator (`RETURNVALUE`, `RETURNVOID`, `JUMP`, `SWITCH_TABLE`, `IJUMP`, `TRAP`, noreturn call).
3. `SWITCH_TABLE` has no direct out-of-range edge to `table->default_target` (its preceding `JUMPIF` carries that edge), and duplicate case targets in `table->targets[]` do not overrun `fb->succs` or misalign `preds` counts.
4. `INLINE_ASM` with goto labels adds edges for every label (`0..nb_labels-1`) and the fall-through `b -> b + 1`.

**Checked by.**
1. `cfg.c: tcc_ir_cfg_build` lines 296-355 (`cfg_build_edges(ir, cfg, 0, ...)` sizes `edge_store`, `cfg_build_edges(ir, cfg, 1, ...)` fills it); empty blocks guarded at line 71.
2. Lines 75-132 (`JUMP`, `JUMPIF`, `INLINE_ASM`, `SWITCH_TABLE`, `IJUMP`, `RETURN*`, `tcc_ir_cfg_instr_ends_flow`).
3. Lines 98-118 (`seen[to] != b` deduplicates `fb->succs` while `preds` matches `!fill` count); NOTHING on `default_target` (by design the preceding `JUMPIF` from `stmt/switch.c: gcase_jump_table` targets `default_target`, though `tcc_ir_cfg_build` line 262 still marks `default_target` as a leader).
4. Lines 87-93 (`tcc_ir_asm_goto_target(ir, q, k) >= 0` stops if an earlier label returns `-1`, e.g. if a label was never noted).

**Tried.**  `out/t07_cfg_edges.c`, `out/t10_cross_jump_rm_cjl.c`, `out/t12_switch_table_cfg.c` (`same`, covering 45 of 54 lines: all branches except unreachable `last < start_idx` at line 72 and invalid switch target at line 106).

**Open.**  Nothing.
