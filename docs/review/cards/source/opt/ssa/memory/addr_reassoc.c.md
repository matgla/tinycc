# source/opt/ssa/memory/addr_reassoc.c

## `ssa_opt_addr_reassoc`

- hash: 50a0aa75ba
- status: draft
- report: load-cse-keeps-load-through-address-taken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Per basic block, groups LOAD_INDEXED/STORE_INDEXED whose index is `x+c`, `x-c` or `c-x` (same base, x, scale, sign); when at least two index computations die, inserts one `B = base +/- (x << scale)` before the first member and rewrites each member to `[B, #(c << scale)]`.

**Needs.**
1. base and x read the same value at the inserted instruction as at every member (TEMP: single def; PARAM: never redefined, never address-taken, no asm/nested-function write).
2. The inserted instruction is placed where base and x are already defined (first member reads them) and on every path to the other members (not at a block's first slot, which may be a jump target).
3. `base + ((x+c) << s) == (base + (x << s)) + (c << s)`: index arithmetic is 32-bit and wraps like the pointer (ILP32); no narrower-than-int add whose result is truncated.
4. The immediate offset fits the access encoding for every width/signedness (-255..4095).
5. Only members whose index def dies are counted as saving; rewriting a non-dead member stays correct.
6. Stale use/def chains after the first group's rewrite do not make a later group wrongly "dead" (only over-counts uses).
7. Inserted instructions keep jump targets, CFG block indices, switch tables, barrel-shift side table (fresh orig_index) consistent; inserted last-first.
8. Width/btype of members is 8/16/32-bit non-complex; float, 64-bit excluded.

**Checked by.**
1. 314 (ar_stable), 94 (def_total), 100 (param_def, addrtaken), 251-264 (param_def incl. POSTINC pointer). TEMP LOAD_POSTINC/STORE_POSTINC pointer advance is not a def in use_def.c:101, so a TEMP pointer advanced only by POSTINC would look stable; no such IR was seen at this pass (0 POSTINC in dump of s1.c).
2. 305-306 (first member at block start dropped); x/base read by the first member's index (179-189).
3. 214 (32-bit wrap of c), 189-191 (64-bit operands rejected), 180 (barrel-shifted add rejected). Narrow-dest adds: no program reached the rewrite (a cast inserts a separate op), so NOTHING direct.
4. 220-221.
5. 319-332.
6. 320-328 (over-count only, conservative).
7. 389/399 cfg_note_insert, insert_instr_at (fresh orig_index), 351-355 order.
8. 161-164.

**Tried.**
- n2.c, p4.c, q2.c, r1.c, v1.c, s1.c: groups with +/-/c-x indices, byte/short/ushort/int/signed, offsets -255..4095, stores, loops, switch/goto/continue blocks, flags-between: all same, rewrite lines ran (115-121 of 126).
- n1.c: narrow unsigned char/short index adds: same, rewrite not reached (lines 318-347 did not run).
- p1.c, q1.c, p3.c, x1.c: base/x redefined in a loop, address-taken (&a, &x), asm "+r" output on the base, nested function writing a/x, stack-passed params: all blocked by the guards (same, rewrite lines not reached, results correct).
- out/p2.c rejected by judge (ARM asm without expects); its non-asm half is p4.c.

**Open.**  PTR_SIZE==8 path (lines 365-392) not run: ARM only. Line 332 (a group of two or more whose index computations do not die, `dead < 2`) never ran; lines 335, 357, 398 are allocation/insertion failure paths. TEMP pointer advanced only by POSTINC not constructed (no POSTINC exists at this pass in the programs tried). Narrow-destination ADD on the index not reached. Weak on stale-chain interaction between several groups sharing a tvr.

## `ar_plain_vreg`

- hash: 94de86849e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  true when the operand is a plain by-value vreg operand (not lval, local, llocal, const).

**Needs.**  none beyond the types (trivial; "no" only drops a candidate).

**Checked by.**  trivial.

**Tried.**  nothing.

**Open.**  nothing.

## `ar_stable`

- hash: cba0064537
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `vr` holds the same value at every instruction in the function where it is visible (specifically at the first member of an `addr_reassoc` group and at all later members).

**Needs.**
1. `vr` is a valid `TEMP` or `PARAM` vreg (`vr >= 0`, `p < nparam` for `PARAM`).
2. If `vr` is a `TEMP`, it has exactly one total definition (instruction or phi) so its single def dominates all uses in the group.
3. If `vr` is a `PARAM`, no instruction in the function writes `vr` (via dest, post-increment pointer update, or stack home) and `vr` is not address-taken or captured by a nested function.
4. No `VAR` (mutable local) is accepted.

**Checked by.**
1. `addr_reassoc.c:100` checks `p >= 0 && p < nparam`; caller `ar_member` checks `ar_plain_vreg` (`irop_has_vreg` implies `vr >= 0`).
2. `addr_reassoc.c:92-95` checks `ssa_opt_vinfo(ctx, vr)` and `ssa_opt_def_total(vi) == 1`.
3. `addr_reassoc.c:100` checks `!param_def[p] && !tcc_ir_vreg_flag_addrtaken_get(ctx->ir, vr)`. Partial gap in caller `ssa_opt_addr_reassoc` (`addr_reassoc.c:257`): `dd.is_lval && q->op != TCCIR_OP_STORE_POSTINC` skips `IROP_TAG_STACKOFF` parameter slot writes, though stack-passed scalar params are still assigned via `ASSIGN` to `PARAM` vreg.
4. `addr_reassoc.c:101` returns 0 for all other vreg types (`VAR`).

**Tried.**  `out/ar_cover.c` (`same`, 5/8 lines), `out/ar_temp_cover.c` (`same`, 7/8 lines: `TEMP`, `PARAM` unchanged, `PARAM` addrtaken), `out/ar_5th_param.c` (`same`, 5th stack param written via `ASSIGN` to `P4`).

**Open.**  Caller `ssa_opt_addr_reassoc` (`addr_reassoc.c:257`) ignores `dd.is_lval` on `STACKOFF` parameter homes, though scalar params are assigned via `ASSIGN`; non-`TEMP`/`PARAM` `VAR` returns 0 (line 101 not hit directly when `ar_member` groups `VAR`).

## `ar_def`

- hash: 5db41313e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  returns the single instruction defining TEMP vr, else NULL.

**Needs.**  1. vr is a TEMP.
2. Exactly one definition, phi included.
3. def_instr is valid and current (not stale after earlier rewrites).

**Checked by.**  1. line 103.
2. line 106 (def_total).
3. line 106 checks def_instr >= 0; staleness NOTHING in this function (ssa vinfo assumed rebuilt by engine).

**Tried.**  a1.c: loops with redefined x, same.

**Open.**  Whether def_instr can be stale after an earlier rewrite in the same pass (the pass inserts instructions only after grouping).

## `ar_sext_source`

- hash: 804841e4a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  LP64 only: matches E = SAR(SHL(ZEXT v,32),32) with single-def temps and returns v with the three dests/shift operands recorded in m, else -1.

**Needs.**  1. Each of E, S, Z has one def (ar_def).
2. Both shifts are by exactly 32.
3. The intermediates are plain vregs.
4. v is a plain, non-64-bit vreg (so the chain really is sext of a 32-bit value).
5. v keeps its value up to the member (stability checked by caller via ar_stable on x_vr).
6. v width: a narrower (8/16-bit) v is zero-extended to 32 before ZEXT, so SAR sext of 32 bits is still equal.

**Checked by.**  1. 118,124,130. 2. 122,128. 3. 122,128,134. 4. 134. 5. caller: ssa_opt_addr_reassoc line 310. 6. NOTHING in this function (the narrow v is widened to 32 bits before ZEXT by the front end; judged same, out/x1.c).

**Tried.**  The function is compiled only under PTR_SIZE==8, so the pack's ARM judge says 'did not run'. Rework 2026-12-10: out/x1.c (int, short and signed char subscripts with +c/-c offsets, unsigned index, an indexed store group) judged on x86_64-tcc (`review_pipeline.py eval --func source/opt/ssa/memory/addr_reassoc.c:ar_sext_source`, x86 mode via review_reach.x86_only): same, 20 of 20 lines of ar_sext_source ran. 6: short/signed char v covered by sumshort/sumschar, same.

**Open.**  SAR on an unsigned dest (an explicit `(long)(int)` cast chain written by the user rather than a subscript) not tried.

## `ar_member`

- hash: 696a63f62c
- status: draft
- report: addr-reassoc-block-end-off-by-one.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Classifies a `LOAD_INDEXED` or `STORE_INDEXED` instruction at `k` as `base[sign * x + c]` (with `sign` in `{+1, -1}`, scale `0..3`, and scaled offset `off`) and populates `ArMember`.

**Needs.**
1. `k` is `LOAD_INDEXED` or `STORE_INDEXED` with plain vreg `base` and `index`, immediate scale `0..3`, and non-complex, non-64-bit integer width (`INT8`/`INT16`/`INT32`).
2. If the index `v` is defined by `ADD`/`SUB`, `d` is single-def (`ssa_opt_def_total == 1`), has no fused barrel shift, has non-64-bit operands, and matches `x + c`, `c + x`, `x - c`, or `c - x` with `IMM32` `c`.
3. Scaled byte offset `c * (1 << s)` fits the target's immediate addressing range (`[-255, 4095]` on ARMv8-M Thumb-2).
4. Caller scans only instructions strictly inside block `b` (`[start_idx, end_idx)`).

**Checked by.**
1. `addr_reassoc.c:154-167`.
2. `addr_reassoc.c:179-212` (`ar_def`, `tcc_ir_barrel_shift_at`, `irop_is_64bit`).
3. `addr_reassoc.c:214-222` (`o < -255 || o > 4095`).
4. NOTHING in caller `ssa_opt_addr_reassoc` (`addr_reassoc.c:273`): `for (int k = lo; k <= hi && k < n; k++)` uses `<= hi` where `hi = cfg->blocks[b].end_idx` is exclusive, grouping the first instruction of block `b + 1` into block `b` (`out/ar_off_by_one.c` -> `hit`, reported in `addr-reassoc-block-end-off-by-one.md`).

**Tried.**  `out/ar_off_by_one.c` (`hit`, -O1/-O2/-Os print `100`, hosts/`-O0` `105`); `out/ar_cover.c` (`same`, 47/52 lines); `out/ar_temp_cover.c` (`same`, 35/52 lines).

**Open.**  `addr-reassoc-block-end-off-by-one.md` in caller `ssa_opt_addr_reassoc` (`addr_reassoc.c:273`).
