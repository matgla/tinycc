# source/opt/ssa/loop/loop_rotate.c

## `ssa_opt_loop_rotate`

- hash: 6f13c2e67f
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Finds natural-loop back-edges in the flat IR, orders them innermost-first, and for each calls try_rotate_loop (top-tested to bottom-tested, in place) or else try_relayout_loop; repeats up to 4 passes while anything changed. Returns the number of loops changed.

**Needs.**
1. Each candidate (header index, end index) describes a real back-edge to a header that dominates the latch.
2. A loop a computed goto can enter in the middle is not a candidate.
3. Inner loops are rotated before the loop that contains them (try_rotate_loop refuses to rotate inside a rotated one).
4. Indices of later candidates stay valid after earlier rewrites, because the CFG is freed after the candidates are taken.
5. Siblings are rotated front to back (a later loop's guard folding reads the earlier loop's exit value).
6. Everything the rewrite itself requires (shape, no external entry, switch tables, annotations) is checked by try_rotate_loop / try_relayout_loop, not here.

**Checked by.**
1. loop_rotate.c (ssa): line 72 (dominates).
2. line 74 (tcc_ir_cfg_loop_has_label_block).
3. lines 127-137 (depth from flood-filled extents) and 145 (sort); the extent of an outer loop whose body lies past the back-edge is only reached through the header's jump targets (lines 111-120).
4. NOTHING in this function; rewrites stay inside the loop's own region (flat/loop/loop_rotate.c: try_rotate_loop overwrites only [hi+2, body_end_jmp]) and header/end indices of other loops do not move.
5. line 145 tie-break on header_idx (loop_nest_cmp).
6. NOTHING here (delegated; not reviewed).

**Tried.**
- 4 for nested loops with continue/break/goto-out (a1, a3, d2, b2, c2): same.
- 3 for 2- and 3-deep nests, inner loop inside while with continue to header (d1 g, b2 h): same.
- 2 for loops entered by `goto *tab[...]` (c1): same (line 75 ran).
- two back-edges to one header via goto (b1 f), switch with continue in body (a3 f, c1 h), sequential loops sharing an IV (b1 m): same.
- break-fall-through, conditional cold tail with abort(), do-while with continue (a2, b1 g/h, a4): same.
- d1.c p / e1.c gave a hit, but the loop_rotate passes made no change there; the fault is in ra:redundant_cmp (see report).

**Open.**  Weak on the rewrite itself: try_rotate_loop (about 800 lines, shape heuristics, body_scan_limit of 100) and try_relayout_loop were only exercised by the programs above; line 153 (a rotation succeeding) did not run in several of them, so the "same" verdicts say little about rotation. Lines 46, 54-55, 71 (impossible/empty paths) never ran. Stale-candidate case (two candidates with the same header being both rotated in one pass) not shown to be reachable. Not looked at: the 4-pass repeat when pass 2 re-finds a loop rotated in pass 1.

## `loop_nest_cmp`

- hash: 8ebbda4f00
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial `tcc_qsort` comparator ordering `IRLoop` candidates deeper-first (`lb->depth - la->depth`) and then by ascending `header_idx`.

**Needs.**  None beyond the types (non-null `const IRLoop *` arguments with non-overflowing `depth` and `header_idx`, guaranteed by `ssa_opt_loop_rotate`).

**Checked by.**  `loop_rotate.c: ssa_opt_loop_rotate` (lines 77, 127–145).

**Tried.**  `t15_loop_nest_cmp.c` (`same`, 6/6 lines covered).

**Open.**  Nothing.
