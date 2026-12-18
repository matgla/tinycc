# source/ir/self_store.c

## `tcc_ir_self_store`

- hash: abe218cc26
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns into NOP a STORE of a TEMP to a frame slot when that TEMP was loaded from the same frame offset earlier in a straight run, and also NOPs the load when the store was the TEMP's only other use.

**Needs.**
1. The store is a direct, non-volatile, non-param frame write and its source is a plain TEMP value (not a dereference, no side annotation such as barrel shift, dead half, zero half, bfi).
2. The TEMP's defining instruction is a LOAD of a direct, non-volatile frame read at the same offset, with load width >= store width (little-endian narrowing keeps the low bytes), and the load is not annotated.
3. Nothing between the load and the store writes any byte of the slot: no call, asm, jump, store through a pointer, overlapping frame store, volatile or other memory destination.
4. Nothing between them redefines the TEMP (including second destinations / slot-3 operands).
5. No other path enters between load and store: no jump target on the store or on any instruction or NOP in between; no taken label address (goto *p, asm goto).
6. The load is removed only when no other read of the TEMP exists: the operand count sees every slot (dest, src1, src2, slot 3), counts NOPs out, and no register alias (reload elimination, identity phi) reads the register.
7. The walk back finds the nearest definition of the TEMP (a LOAD that is lval-destination or non-frame stops the search without a match).

**Checked by.**
1. 229 sc_frame_access (non-lval, vreg, param, volatile tests: 57, 62), 231 sc_temp_value (73-76), 237 sc_annotated (190-193). Nothing here limits a STRUCT-typed store: sc_width returns 0 for it (49), so it is skipped.
2. 252-257 (frame_access of src1, loff == off, lwidth >= width, !annotated, dest not lval).
3. 260 sc_clobbers (166 whitelist of plain ops; 177-178 overlap; 179-182 memory destinations; 183-185 TEMP lval). Gap candidate: a non-STORE op with an lval VAR/PARAM destination returns 0 at 186; not reached by any op I know (only STORE has lval dest).
4. 174 (dest vreg equals vr). Second-destination ops: not in the whitelist or dest vreg only; UMULL / ADC_* are whitelisted and only their dest is compared (see Open).
5. 237 (store is_jump_target), 247 and 262 (jump targets between), 199 (func_has_label_addr). asm goto targets: asm is not a whitelisted op, but a label reached only by asm goto between load and store would need is_jump_target set by the frontend; NOTHING in this function ensures it (relies on the flag).
6. 205-219 (occ over four slots, NOPs skipped), 276 (occ == 1 and !phi_pinned). Whether a register alias exists that is not marked phi_pinned: NOTHING here, relies on the comment at 271-274.
7. 252 (nearest def via backward walk, stops at break).

**Tried.**
- 5: not attacked (asm goto program not built, pass seldom fires in the shapes I could construct).
- 6 (alias): not attacked beyond ref.c (tests/ir_tests/683_post_ra_frame_reads.c) which passes.
- 3 and 4: struct-rotation programs (copies of whole structs between slots, with an extra field store, pointer store, memset, memcpy between copies) with int, long long, double, short, signed char and mixed int/short/char members: out/c*.c, d*.c, e*.c, f1-f4.c, g1-g4.c, i1-i4.c, j1-j4.c. All "same". Only ref.c, f1-f4 and j1 reached the deletion lines (268-279); the others were "same" with lines 268-270 not run.
- g1-g4: control flow (if, loop, address-taken struct) between copies: pass did not fire (store not removed), so conditions 3 and 5 are attacked only weakly.

**Open.**  Weak: the removal fired in few programs (about 6 of 40 judged). Not examined: ops with two destination vregs (UMULL, ADC_GEN) whether sc_clobbers sees the second one; whether other passes keep is_jump_target exact for NOP-ed instructions and asm goto labels; 64-bit TEMP loaded with width 8 and stored with width 4 from the high half (no operand encoding for a high half found in tccir_operand.h, so assumed impossible). No new bug found; no known bug (docs/bugs) hit.

## `sc_width`

- hash: 909d1265d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of an operand's btype (1/2/4/8), 0 for anything else (struct, void, bool...).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed

**Open.**  nothing

## `sc_frame_access`

- hash: cbff458a3b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and sets offset and width when op is a non-volatile, vreg-less, non-param lvalue frame access of known scalar width.

**Needs.**
1. The operand is a direct frame access (no pointer vreg), not a param/incoming-arg slot.
2. Not volatile.
3. The stack offset is the final frame offset (pass runs after regalloc) and the btype is the access width.
4. A width of 0 (struct/unknown) is refused, never guessed.

**Checked by.**
1. line 57 (vreg>=0, is_param, !is_lval) and 60 (tag STACKOFF or local/llocal VREG tag).
2. line 62 (func_has_volatile_access gate then per-operand mark).
3. self_store.c: tcc_ir_self_store (runs on final IR, see header comment); line 65-66 for width.
4. line 66.

**Tried.**  p3.c (union byte/half/64-bit/float overlapping writes between load and store, a1..a5): same, frame-overlap path of sc_clobbers lines 177-178 ran. p1/p2/p4/p5 struct and array copies: same. Lines 61-63 (llocal/volatile) never ran.

**Open.**  Volatile path (62-63) and the llocal/local VREG tag path not executed. Does the btype of a STACKOFF lval always equal the access type (bitfield or cast-through-lvalue operands)? Not probed.

## `sc_temp_value`

- hash: bc5590b038
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the vreg when op is a plain TEMP read (not lval, not llocal, VREG tag), else -1.

**Needs.**
1. The operand is the TEMP itself, not a dereference of it.
2. TEMP, not VAR/PARAM.

**Checked by.**
1. line 73 (is_lval, llocal) and 75 (tag).
2. line 73 (type check).

**Tried.**  p1-p5 reached lines 72-73 and 77; line 76 (non-VREG tag return) never ran, harmless since it only refuses.

**Open.**  Line 76 not run; refusing is safe.

## `sc_has_slot3`

- hash: c593f73ba8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the op carries a fourth operand slot.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed

**Open.**  nothing

## `sc_slot`

- hash: cfa1446e11
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand number s (0 dest, 1 src1, 2 src2, 3 extra) of a quad, or IROP_NONE when the op lacks it.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed

**Open.**  Used only for TEMP occurrence counting; slot 3 is read without a pool-bounds check (src slots are checked by the getters). Not probed.

## `sc_clobbers`

- hash: cf16c5ec2e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when q may write frame bytes [off,off+width) or redefine vr; unknown ops count as clobbering.

**Needs.**
1. Every op that is not plain (calls, jumps, asm, STORE_INDEXED...) is a clobber.
2. A plain op writes memory only through its dest operand.
3. A write to a frame slot overlapping [off,off+width) is detected.
4. A write through a pointer (vreg lval, STORE, TEMP lval) is a clobber.
5. A redefinition of vr is a clobber.
6. A VAR/PARAM dest (including lval) writes no frame bytes of the slot.
7. Ops with a second output or a hidden memory write are not plain.

**Checked by.**
1. line 166 with sc_plain_op.
2. sc_plain_op list (line 100-160) + line 168-170.
3. line 177-178 (interval overlap); struct dests (width 0) fall to 179-180 and count as a clobber.
4. lines 179-185.
5. line 174.
6. line 186 only; no check of is_lval for VAR dests (inconsistent with the TEMP case at 185). NOTHING further: I could not build a non-STORE op with an lval VAR dest.
7. NOTHING beyond the op list (UMULL/PACK64/ADC_GEN second outputs are not examined).

**Tried.**  p3.c (a1-a5): overlap detection by byte/half/word/64-bit/float union writes: same. p4.c (writes through pointers, struct copies): same, but lines 177-186 not reached. p5.c (struct/memcpy/memmove chains): same, 177-186 not reached. Only 5 programs; none reached 179-186 or 172.

**Open.**  Lines 167-169, 172, 179-186 never run: store through pointer between load and store, TEMP lval, VAR lval dest unexercised. The VAR-lval-returns-0 asymmetry (186 vs 185) and second-output ops (UMULL, PACK64) are doubtful but I made no program that reaches them; self_store rarely fires at all in small programs.

## `sc_annotated`

- hash: 4405d4b5b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a side table (barrel shift, shift64 dead half, zero half64, bfi params) annotates q; answer yes only makes callers skip.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed

**Open.**  nothing

## `sc_plain_op`

- hash: bd1d055f8b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `op` neither transfers control nor writes memory other than through its destination operand.

**Needs.**
1. No op returning 1 is a branch, call, indirect jump, inline asm, `SETJMP`/`LONGJMP`, `RETURN*`, `TRAP`, `BLOCK_COPY`, `VLA_*`, or `LOAD_POSTINC`/`STORE_POSTINC` (implicit pointer write-back).
2. Any soft-float op listed (`FADD`..`FCMP`, `CVT_*`, `FMIN`, `FMAX`) that lowers to a runtime libcall does not clobber caller frame slots `[off, off + width)` or live `vr` registers.

**Checked by.**
1. `self_store.c`: 102-159 (`switch` + `tcc_ir_op_is_mac(op)`).
2. AAPCS frame isolation + RA call-clobbering rules (`regalloc.c`: intervals crossing implicit FP calls are caller-save-free or spilled).

**Tried.**  `out/p03_complex_phi.c`, `out/p06_complex_ssa_phi.c`, `out/p11_ke_switch_narrow.c`, `out/p12_ssa_var_defs_dom.c`, `out/p13_capture_lookup.c`, `out/p15_ke_bfi_bitfield.c`, `out/p35_ke_ret_struct_and_load.c` all judged `same` (4/6 lines ran).

**Open.**  Lines 157-158 (`default: return tcc_ir_op_is_mac(op);` for `UMAAL`/`FMA`/`SMLABB`) were not reached in `DIR/judge` coverage (`p29` did not hit `self_store` over `FMA`).
