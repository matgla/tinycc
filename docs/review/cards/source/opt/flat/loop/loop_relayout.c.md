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

## `relayout_map`

- hash: 9dc04c0f98
- status: draft
- report: loop-relayout-stale-label-pos.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Maps an old instruction index `old` to its post-permutation index across `[m->region_start, m->region_end]` (leaving indices outside the region unchanged, mapping body/effective-latch/backedge to their new offsets, `region_end`/leading-latch-NOPs to `new_latch_start`, and `tramp_idx`/trailing-gap-NOPs to `new_body_start`).

**Needs.**
1. `m`'s subranges `[body_start, body_end]`, `[eff_latch_start, latch_end]`, `backedge_idx`, `[latch_start, eff_latch_start)`, `region_start`, and `region_end` partition `[region_start, region_end]` consistently with `try_relayout_loop`'s buffer copy, and any index in `[latch_start, eff_latch_start)` or `(backedge_idx, body_start)` is a dead `NOP`.
2. Every branch or jump table or label referencing an index in `[region_start, region_end]` (`JUMP`, `JUMPIF`, `SWITCH_TABLE`, and `ir->label_pos` for `asm goto` / `goto *p`) is remapped through `relayout_map` (and `orig_index` anchors updated/cleared accordingly).

**Checked by.**
1. Lines 79-93 (`relayout_map`) match `loop_relayout.c: try_relayout_loop` (218-220, 253-255, 290-320).
2. `loop_relayout.c: relayout_retarget` (100-118) remaps `JUMP`, `JUMPIF`, and `SWITCH_TABLE`, and `try_relayout_loop` (281-283) rejects `IJUMP` inside `[region_start, region_end]`; NOTHING remaps `ir->label_pos` or clears `orig_index` on the zeroed/NOPed `tramp_idx` and `body_end_jmp` slots, causing `asm goto` to a label on `body_end_jmp` to jump past `new_backedge` out of the loop (hit in `out/p20_relayout_end_label.c`, report `loop-relayout-stale-label-pos.md`).

**Tried.**  `out/p20_relayout_end_label.c` (`hit` at `-O1`/`-O2`/`-Os`, `103` vs `206`, fixed by `TCC_DISABLE_PASS=loop_relayout`), `out/p18_relayout_asm_goto_label.c` (`same`), `out/p19_insert_and_relayout_cov.c` (`same`), `out/p08_iv_asm_goto_exit.c` (`same`), `out/p11_fph_restrict_and_writes.c` (`same` on QEMU/hosts).

**Open.**  Lines 80, 83-86, 89-90, 93 of `relayout_map` were not hit by `relayout_retarget` in the non-hitting `same` tests because the surviving `JUMP`/`JUMPIF`/`SWITCH_TABLE` targets inside `[region_start, region_end]` in those tests were `body_start` and `header_idx` (and `relayout_retarget` already skips `old_target < region_start || old_target > region_end` before calling `relayout_map`, making line 80 reachable only via `SWITCH_TABLE`).

## `relayout_retarget`

- hash: f77f7d9e83
- status: draft
- report: loop-relayout-stale-label-pos.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Remaps `JUMP`, `JUMPIF`, and `SWITCH_TABLE` targets entering `[m->region_start, m->region_end]` via `relayout_map`, widens frame scopes over that span, and recomputes `is_jump_target` inside it.

**Needs.**
1. Every `JUMP` and `JUMPIF` target in `0..n-1` landing inside `[region_start, region_end]` is remapped via `relayout_map`.
2. Every `SWITCH_TABLE` `default_target` and `targets[j]` landing inside `[region_start, region_end]` is remapped via `relayout_map`.
3. `relayout_map` maps every old index in `[region_start, region_end]` to its relocated instruction or successor (no live instructions in `[latch_start, eff_latch_start)` or `(backedge_idx, body_start)`, no `IJUMP` in `[region_start, region_end]`, no header `JUMPIF` exiting into `(region_start, region_end] \ {body_start}`).
4. Block scopes (`frame_objs`) starting or ending in `(region_start, region_end]` are widened so no relocated instruction escapes its slot's scope.
5. `is_jump_target` over `[region_start, region_end]` is cleared and set for all surviving branch and switch targets in `[region_start, region_end]`.
6. Every `ir->label_pos` anchor (`asm goto` / `goto *p` label) inside `[region_start, region_end]` is remapped via `relayout_map`, re-anchored to the new `orig_index`, and marked `is_jump_target`.

**Checked by.**
1. `loop_relayout.c`: lines 100-110.
2. `loop_relayout.c`: lines 112-118.
3. `loop_relayout.c`: `try_relayout_loop` lines 218-220, 253-255, 269-283, and `relayout_map` lines 77-94.
4. `loop_relayout.c`: line 120 (`tcc_ir_frame_scope_widen`).
5. `loop_relayout.c`: lines 125-144 (except `label_pos` targets in condition 6).
6. NOTHING (known open bug: `docs/bugs/loop-relayout-stale-label-pos.md`).

**Tried.**  `p11_relayout_switch_and_scope.c`, `p16_relayout_switch_table.c`, `p21_relayout_default_target.c` (34/34 lines ran, `same`: short-circuit header, `continue`, block-scoped local, and 6+ case `SWITCH_TABLE` with `default: continue;` inside the relayouted loop).

**Open.**  `docs/bugs/loop-relayout-stale-label-pos.md` remains open for un-remapped `ir->label_pos` anchors (`asm goto` / `goto *p`).
