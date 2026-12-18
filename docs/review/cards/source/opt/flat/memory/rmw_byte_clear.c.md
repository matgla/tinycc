# source/opt/flat/memory/rmw_byte_clear.c

## `tcc_ir_opt_rmw_byte_clear`

- hash: 92c6642a22
- status: draft
- report: rmw-byte-clear-folds-add-of-a-load.md, rmw-byte-clear-extra-scan-ignores-mla-accum.md, rmw-byte-clear-ignores-phi-operand-use.md, rmw-byte-clear-run-crosses-jump-target.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Returns the number of rewrites; replaces a word load-AND-store pair, or a run of such pairs on one
address whose cleared bits cover byte 0, by one byte store of zero, NOPing the ANDs and, when the address is
one same-block `ADD #imm` away from a base register, the ADD too (the store becomes `STORE_INDEXED`).

**Needs.**
1. The AND reads the 32-bit word at address A through a vreg deref, not a narrower or a 64-bit load.
2. The mask clears exactly bits 0..7 (byte 0 of the word), and in a run the pairs' masks together clear exactly those bits.
3. Neither the load nor the store is volatile.
4. The AND's result temp is read by nothing except the store.
5. The store is the next non-NOP instruction after the AND, in the same block, and writes the same word at A with the same width.
6. The value the store writes is the AND's result itself, not a read through that temp.
7. Nothing between the AND and its store can change A or observe the word's old value.
8. (run) The pairs are on the same address and only NOPs separate one pair's store from the next pair's AND, with no jump target among them.
9. (fold) The ADD is the nearest definition of the address temp before the AND, in the same block, its offset is an immediate in [-255, 4095], and its base is a pointer value held in a register.
10. (fold) The address temp has no other reader anywhere in the function, in any operand slot.
11. (fold) The ADD's base vreg holds at the store the value it held at the ADD.
12. The target is little-endian, so bits 0..7 of the word live at A.
13. The four new pool operands of the `STORE_INDEXED` fit.

**Checked by.**
1. 382 (lval) and 384-389 (only a 32-bit AND carries the immediate 0xFFFFFF00); the width of the deref itself: NOTHING.
2. 388; 226-229 and 310.
3. 390, 416; 223, 246.
4. 412 and 421; 234 and 253 -- both through `tcc_ir_vreg_has_single_use`, which does not count phi operands: rmw-byte-clear-value-temp-read-by-phi.md.
5. 398-419; 237-256. The store's width: NOTHING.
6. 412 compares vregs only; NOTHING.
7. 398-400 (only NOPs in between).
8. 294-303 for adjacency and address; the jump target is not a boundary because 298 uses `ir_xform_same_block`, which drops `IR_HZ_JOIN` (source/opt/util/xform.c:27): rmw-byte-clear-run-crosses-jump-target.md.
9. 429-449 and 480; the base being a register value: NOTHING at 439 (`irop_has_vreg(s1)` only), although the run path's helper tests it at 137: rmw-byte-clear-folds-add-of-a-load.md.
10. 451-479 -- the loop reads dest, src1 and src2 only, so the MLA accumulator at pool[+3] is invisible (the run path's helper does test it, 184-189): rmw-byte-clear-extra-scan-ignores-mla-accum.md. Phi operands are invisible too: the known rmw-byte-clear-ignores-phi-operand-use.md.
11. NOTHING.
12. NOTHING (backend/arch/arm/arm.c:77 sets `big_endian = 0`; no architecture config sets it to 1).
13. 485-488.

**Tried.**
1. p1.c, p2.c, p5.c, a4.c: 8-bit and 16-bit RMWs, a 32-bit load with a 16-bit store through a union, and a 64-bit RMW -- earlier passes turn the narrow load into its own LOAD, so the pair never matches, and a 64-bit mask reads as a pool index through `irop_get_imm32` on this target.
5. The same programs: the store-width mismatch could not be reached from C.
6. No C shape found that makes the store's src1 a deref of the AND's result.
11. a13.c: the base is a local whose address is taken and which is rewritten between the ADD and the store -- "same", 84 of 113 lines ran.
12. Nothing to run; no architecture config in the tree sets `big_endian`.
- a1c.c, a12.c, a14.c (a fold whose base is a loaded vreg, a plain bitfield run with its ADD fold, a base read from a frame slot): "same"; the DCE the caller reruns on stale counts did not drop the base's definition.

**Open.**
- x86_64 (`PTR_SIZE == 8`): `irop_get_imm32` resolves an I64 operand's pooled value, so a 64-bit AND with mask
  0xFFFFFFFFFFFFFF00 would read as 0xFFFFFF00 and pass line 388; the judge here only builds armv8m-tcc.
- The run path shares the value-temp/phi hole (line 234) and `rmw_byte_clear_vreg_used_elsewhere` checks only
  `TCCIR_OP_MLA` (184), not the other `tcc_ir_op_is_mac` ops; those are written after this pass, and no program
  was built for either.
- Whether `ssa_opt_dce` on the caller's stale use counts can drop something the fold newly reads: only a1c.c
  was run against it.
- Reviewed all of 370-521 and the helpers 62-368; no line range skipped.

## `rmw_byte_clear_runs`

- hash: 77068f1305
- status: draft
- report: rmw-byte-clear-same-key-base-redefined.md, rmw-byte-clear-run-crosses-jump-target.md, rmw-byte-clear-extra-scan-ignores-mla-accum.md, rmw-byte-clear-folds-add-of-a-load.md, rmw-byte-clear-ignores-phi-operand-use.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces a run of adjacent `*a = *a & mask` pairs, whose cleared bits together make up the low byte, by one byte store of 0 (STORE_INDEXED off the ADD's base when the ADD can be folded).

**Needs.**
1. All pairs address the same word.
2. The base used by the key and by STORE_INDEXED still has the value the ADD read.
3. No path enters the run half-way.
4. Nothing between the pairs reads or writes the word or does anything else.
5. Each mask clears bits only in the low byte, and together they clear all eight.
6. Each store keeps the other bytes unchanged: the AND reads at least as many bytes as the STORE writes.
7. No access is volatile.
8. Each AND result is used only by its store.
9. A removed ADD's temp has no other reader.
10. The ADD's base is a register value, not a memory read.
11. The folded offset is encodable.

**Checked by.**
1. rmw_byte_clear.c:302 (compares vreg and offset only; wrong, see 2)
2. NOTHING (new report: same-key-base-redefined)
3. NOTHING for jump targets (:298 does not stop them; run-crosses-jump-target)
4. :294-300 (only NOPs are skipped; anything else must itself match as a pair)
5. :228, :310
6. NOTHING in this function or match_pair (no btype test)
7. :223, :246
8. :234
9. :319, :335 (incomplete: MLA-accum and phi reports)
10. :137 (see folds-add-of-a-load report)
11. :141

**Tried.**
- 6: `*p = *(unsigned char *)p & ~0x0f` twice (width.c): missed, the narrow LOAD stays separate from the AND.
- 6: short and signed char `&=` pairs (sw.c): missed.
- 5: 64-bit `&=` with zero- and sign-extended masks (wide.c): missed.
- 7: volatile word `&=` pairs (volat.c): missed, so the guard was not exercised.
- 1: two different pointers, interleaved, also aliased (mix.c): same, no run was formed.
- 2: one temp with the base reassigned (redef.c, redef2.c), CSE'd temps (fold1.c): missed.
- 2: bit-field struct and loop variants (fields.c): missed.
- 2: two ADDs with the base reassigned between them (twoadd.c, glob.c): hit.

**Open.**  Weak coverage: apart from the two hits, no program got past the first match (mix.c reached the scan loop only). With a single address temp, the second load is forwarded from the first AND before this pass, so the ordinary run did not form. The non-fold rewrite (:357-359), the 16-entry cap and the ADD removal for earlier pairs with another reader were not exercised by a dedicated program. Condition 6 relies on load fusion never producing a narrow lval AND source, which was not verified in the fusing pass.

## `rmw_byte_clear_resolve_addr`

- hash: c7bb87f7a8
- status: draft
- report: rmw-byte-clear-same-key-base-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives the address key (base vreg, offset) of a store's address: the vreg itself, or the base and immediate of its same-block `ADD vreg, #imm`.
**Needs.**
1. addr is an lval with a vreg.
2. If the ADD is used, its base is not redefined between the ADD and `before_idx` (the key must name the same value at the store).
3. The ADD is the latest def of addr_vr before the store.
**Checked by.**
1. lines 73-78.
2. NOTHING (known: rmw-byte-clear-same-key-base-redefined.md).
3. tcc_ir_find_defining_instruction (vreg_def_use.c) walks back for the nearest def.
**Tried.**  Reassigning the base between ADD and store (out/a.c): hit at -O1/-O2/-Os, but not in this pass: `TCC_DISABLE_PASS=ssa:rmw_byte_clear` leaves it wrong, `TCC_DISABLE_PASS=ssa:target_gens` fixes it; the ARM load/store generators fuse `P0 ADD #4` into LOAD_INDEXED/STORE_INDEXED after `P0 <-- P1` (known: docs/bugs/arm-store-add-imm-fusion-base-param-rewritten.md). r1.c (p+1 runs, same key from two temps, returned address, no ADD): same, 19 of 23 lines. r2.c (g, run joined across a forward goto's label): irexec, the known docs/bugs/rmw-byte-clear-run-crosses-jump-target.md.
**Open.**  Another def of addr_vr in a different block joined by a jump: ir_xform_same_block covers it only as far as I read.

## `rmw_byte_clear_same_addr`

- hash: 3e81eb531a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: equality of the two keys.
**Needs.**  none beyond the types.
**Checked by.**  n/a.
**Tried.**  r1.c, r3.c: 2 of 2 lines ran, same.
**Open.**  Whether equal keys name the same word is the resolver's job (see its section).

## `rmw_byte_clear_find_foldable_add`

- hash: c285bce7ad
- status: draft
- report: rmw-byte-clear-addrtaken-base-written-between.md, rmw-byte-clear-same-key-base-redefined.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Checks whether `addr_op`'s vreg is defined in the same block by `ADD base, #imm` with `imm` in `[-255, 4095]` and non-lval `base` having a vreg, returning `def_idx` and `base` to fold into `STORE_INDEXED`.

**Needs.**
1. `addr_op` is an lvalue with `addr_vr >= 0` whose defining instruction `def_idx` before `before_idx` is `TCCIR_OP_ADD` in the same block (not crossing joins/`IJUMP`/`asm goto`).
2. `add_src1` is `IROP_TAG_VREG` (non-lval, not `STACKOFF`) and `add_src2` is a non-symbol immediate in `[-255, 4095]`.
3. `add_src1` is not modified between `def_idx` and `before_idx`, neither by a vreg-defining instruction nor via memory/call when `add_src1` is an address-taken `PARAM`/`VAR`.
4. `defq` has no barrel shift on `src2`.

**Checked by.**
1. `rmw_byte_clear.c:121-133` (`ir_xform_same_block` uses `IR_LEGACY_GAP` at `xform.c:26-29`)
2. `rmw_byte_clear.c:137-142` (`irop_has_vreg` is true for `STACKOFF` with `vreg != -1`; NOTHING for `IROP_TAG_VREG` or `!irop_is_sym(add_src2)`)
3. NOTHING (neither vreg redefinition nor address-taken `PARAM`/`VAR` memory write between `def_idx` and `before_idx` is checked — `rmw-byte-clear-same-key-base-redefined.md` and `rmw-byte-clear-addrtaken-base-written-between.md`)
4. NOTHING (no `tcc_ir_barrel_shift_at` check).

**Tried.**  `out/test_rmw_runs_redef2.c`, `out/test_rse_rmw.c` (`hit` at `-O1`/`-O2`/`-Os` via sibling `tcc_ir_opt_rmw_byte_clear` lines 429-482: `*pp = q` overwrites address-taken `P0` between `ADD` and `STORE`, `same` with `TCC_DISABLE_PASS=ssa:rmw_byte_clear`). `out/test_rmw_clear_display.c` (19/24 lines of `rmw_byte_clear_find_foldable_add`, `same`).

**Open.**  `rmw-byte-clear-addrtaken-base-written-between.md` filed; `rmw-byte-clear-same-key-base-redefined.md` is open; `IROP_TAG_VREG` / `!irop_is_sym` / `IR_LEGACY_GAP` checks remain by inspection.

## `rmw_byte_clear_vreg_used_elsewhere`

- hash: 777673f116
- status: draft
- report: rmw-byte-clear-extra-scan-ignores-mla-accum.md, rmw-byte-clear-ignores-phi-operand-use.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 if any instruction outside three skipped ones reads vr (dest lval, src1, src2, MLA accum); the caller NOPs the ADD only on 0.
**Needs.**
1. Every operand slot that can hold vr is looked at.
2. Phi operands are looked at.
**Checked by.**
1. dest/src1/src2 (lines 168-183); MLA accum is read at line 184-189 in this tree, the report names it as missing.
2. NOTHING (known: rmw-byte-clear-ignores-phi-operand-use.md).
**Tried.**  No program ran it. r1.c, r3.c (backward goto to a label between two clears on p+1, ADD and last store in one block) and r2.c reach the run path but no run is folded with `can_fold_add`: two adjacent load-AND-store pairs on one key survive load_cse only when the key is wrong (rmw-byte-clear-same-key-base-redefined.md) or a label splits them. Both slot gaps are open reports.
- Rework 2026-12-10: u1.c (two word clears on `b+4`, valid a.c): missed, load_cse/fold join them into one `AND #-256` (dump: ssa:fold after load_cse), so only the single-pair path at the bottom of tcc_ir_opt_rmw_byte_clear runs. u2.c (bitfield clears in byte 0 at offset 4, the pass's motivating pattern): same, single pairs only, did not run. u3.c (16-bit then 32-bit clears through a union, to defeat store-to-load forwarding): same, did not run: a narrow access stays `LOAD` + `AND` (not an AND on an lval), so match_pair (line 220) refuses it; signed-char form (dump only) the same.
- Rework 3 (2026-12-10): out/v1.c: two address temps `p+1` taken before and after `p += k` (key (P0, 4), different vregs, so load_cse cannot join the pairs), called with k == 0 so the two addresses are equal and the folded run is correct; g() also returns the second address. IR (-O1) after ssa:rmw_byte_clear: both ADDs and the first pair gone, `P0 <-- #0 STORE_INDEXED #4`. Judge: `irexec` (O1, f, ssa:rmw_byte_clear, input 1: the interpreter's other input k != 0 is the open rmw-byte-clear-same-key-base-redefined.md; the QEMU outputs of every level agree), coverage 19 of 25 lines of rmw_byte_clear_vreg_used_elsewhere ran; not: 155, 172, 182, 186-188 (the vr < 0 return, and the dest-lval, src2 and MLA-accum hits).
**Open.**  Ran (v1.c). The dest-lval, src2 and MLA-accumulator hits (lines 172, 182, 186-188) were not met; phi operands not looked at (known report). Operand slots of other ops with more than three operands.

## `rmw_byte_clear_match_pair`

- hash: b06c736581
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Matches `AND T = [addr] & #mask ; STORE [addr] = T` (adjacent, one block) where the mask clears only bits of the low byte, and fills the pair record (address key, clear bits, optional foldable ADD).

**Needs.**
1. The AND's load and the STORE use the same address (same base, same offset/displacement, same vreg value at both).
2. The load width and the store width are the same, so that a byte store of 0 into the low byte equals the word RMW (nothing else in the stored value is lost).
3. The AND result is used only by the STORE (single use).
4. No other instruction/jump target lies between AND and STORE; neither access is volatile.
5. The AND is a 32-bit operation: the immediate's low 32 bits are the whole mask (no high half cleared).
6. The address vreg is not redefined between the ADD that gives the key and the store (key stays valid).
7. The ADD may be folded only if nothing else reads the address temp (checked by the caller, not here).

**Checked by.**
1. 255: only the vreg equality (irop_get_vreg); offset/btype of the lval operands is not compared. Weak, see Open.
2. NOTHING (no btype comparison of and_src1 vs store_dest in this function).
3. 234 tcc_ir_vreg_has_single_use.
4. 240 ir_xform_same_block, 238 adjacency, 223, 246 volatile.
5. NOTHING (228 looks only at the low 32 bits; a 64-bit AND never got an lval src1 here, see Tried).
6. NOTHING (known: rmw-byte-clear-same-key-base-redefined.md; 83-99 key from an ADD found by tcc_ir_find_defining_instruction).
7. caller (rmw_byte_clear_vreg_used_elsewhere); known reports: rmw-byte-clear-extra-scan-ignores-mla-accum.md, rmw-byte-clear-ignores-phi-operand-use.md, rmw-byte-clear-folds-add-of-a-load.md.

**Tried.**
- 2: `*(unsigned*)p = *(unsigned char*)p & ~0xf` pairs (out/a1.c, a2.c, a3.c): missed, the load is not fused into the AND so line 220 rejects. Not shown safe.
- 5: 64-bit `*p &= 0x00000000FFFFFF0F` pairs (out/b1.c): same, line 220 rejects (64-bit loads not fused).
- 1/2: bitfield clears in 8/16/32-bit containers, byte containers, 64-bit container, two pointers interleaved, aliased pointers (out/b2.c, c1.c): same, 36 of 49 lines ran, results agree.
- plain `*p &= ~0xf; *p &= ~0xf0` on unsigned and unsigned char (c1.c): same.

**Open.**  Only bitfield-style fused AND loads reach lines 223+; I found no way to make load and store widths or offsets differ on a fused AND, so 1 and 2 are attacked, not guarded. 5 and 6 unreviewed beyond the known report. b3.c is unclean (uninitialised padding), not a finding. No new bugs.
