# source/opt/flat/loop/loop_relayout.c

## `try_relayout_loop`

- hash: ffeb8fa1ca
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Permutes a top-tested `for`-shaped loop region (trampoline JUMP, latch, back-edge JUMP, body, body->latch JUMP) into `body, latch, back-edge` in place, remaps every jump/switch target into the region, and returns 1; returns 0 when the shape does not match.

**Needs.**
1. Control reaches the trampoline from the header only by fall-through (no unconditional transfer in the test chain).
2. The trampoline's target is the body, which lies after the back edge with only NOPs between (nothing live is overwritten).
3. The latch is the contiguous span trampoline+1 .. back edge-1, ending in the first JUMP to the header; it falls through to the back edge.
4. The body's first JUMP into the latch is an unconditional transfer, so eliding it (body falls into the latch) preserves behaviour; code after it (a "tail" reached by branches) stays in place and still jumps to the latch.
5. Latch instructions ahead of the jump's actual target are dead NOPs (else deleted).
6. No header exit lands inside the region except at the body.
7. No IJUMP in the region (targets cannot be remapped).
8. Every JUMP/JUMPIF/switch-table target inside the old region has an exact new index (relayout_map total, covers tramp, gap, elided jump).
9. Frame-object lifetimes covering the region are widened to the whole region.
10. is_jump_target is correct afterwards.
11. Every other table holding instruction indices (label_pos for address-taken labels, asm-goto labels, switch_heads) is still right or is resynced.
12. Candidates later in the caller's list (stale header_idx/end_idx) are not invalidated by the permutation.

**Checked by.**
1. line 186 (RJ header-transfer), 176-185.
2. lines 216-220.
3. lines 197-212 (back edge search, empty-latch); fall-through into the back edge follows from the contiguous span.
4. line 176/225-241 pick a JUMP, which is unconditional by op; tail stays and is retargeted by relayout_retarget 100-110.
5. lines 253-255.
6. lines 269-277.
7. lines 281-283.
8. relayout_map 77-94 (total, falls back to new_body_start / new_latch_start), relayout_retarget 100-118.
9. line 120 (frame_scope_widen).
10. lines 125-143.
11. NOTHING for label_pos (label_resolve re-anchors by orig_index which the permutation keeps, but a label anchored on the elided tramp/body JUMP falls back to the stale index, and cfg.c:283 reads label_pos[1] unsynced). switch_heads: function_pipeline.c:441-443 clears it before this pass.
12. NOTHING in this function; caller loop_rotate.c sorts nested loops first (loop_nest_cmp), so permuted regions contain only already-processed loops.

**Tried.**
- 11: computed goto into a loop body / to a label ending the body (b1.c, b3.c): loop_rotate never ran in functions with label addresses ("missed"), so unreachable that way; h2 variant exposed a separate tcc -O0 difference (b2.c, not relayout related).
- 12: 30 random nested loop programs (generator: for/while/do/short-circuit/switch/continue/break/goto out, depth 3, r1..r25.c) all "same".
- 4/8: continue before a tail, switch with continue/fallthrough, continue in the increment, goto to label at end of body, goto into body from outside, statement-expression in the increment (a1, a2, d1.c): "same".
- 9: block-scope arrays and VLAs in body with continue/break, arrays in the latch, sibling arrays after the loop (c1.c): "same".

**Open.**  Lines 238, 254-255, 276, 283, 288 never ran (the RJ guards for body-jumps-to-backedge, live-latch-gap, exit-inside-region, ijump, no-room), so those guards are attacked but not shown to fire or needed. asm goto labels (asm_label_note) not tried (no portable asm). The weak spot is need 11 for label_pos, reachable only if an IR flow ever runs this pass with address-taken labels; the SSA loop passes appear to be skipped then.
