# source/opt/ra/umaal_fusion.c

## `umaal_try_const_carry`

- hash: 4cea616ed7
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites the chain `t1 = K ADD z; t2 = UMULL(a,b) ADD ZEXT(lo32(t1)); S = ... (t2 SHR 32) ... hi32(t1)` (K a 64-bit literal, z a
zero-extended word) into `zz = PACK64 z.word, K.lo; t2 = UMAAL a b zz` and replaces hi32(t1) by the literal K.hi, folded into the neighbouring
literal addend when there is one; returns 1 on a rewrite, else 0 with the IR untouched.

**Needs.**
1. Shape: t2 is an ADD64 of one UMULL (single def, single use) and ZEXT(lo32(t1)); every link (zz, w1) has one def and one use.
2. z is a word: ZEXT of a 32-bit value, or logical SHR #32 of a 64-bit value, so z < 2^32.
3. P + z + K.lo cannot overflow 64 bits (true by the widths) and hi32(t1) = K.hi + carry does not wrap: K.hi != 0xFFFFFFFF.
4. t1 is read exactly twice (lo32, hi32); hi32(t1) (zw, possibly through lo32/ZEXT) reaches S only as an addend, directly or through one `y = zw ADD x`.
5. t2 is read exactly twice: lo32(t2) and `h = t2 SHR #32`; h reaches S only as an addend. (t2' = t2 + carry*2^32 only changes hi32.)
6. The shifts are logical 64-bit shifts by 32; the narrowings are real 64->32 / 32->64 conversions of plain vregs, not lvalues, no barrel shift.
7. Original reads of a, b (at the UMULL) and of the z word (at its ZEXT) see the same value as the new reads (at the UMAAL at i, and at the PACK64 at zz).
8. No label, jump or other control flow in the rewritten range, so the straight-line move of the product is valid.
9. The 64-bit literal is read with the right value (imm32 sign-extended, pool i64) and K.hi + yk is formed modulo 2^64.
10. The census (mentions, ndefs) used by later matches in the same pass is not left claiming facts the rewrite broke.

**Checked by.**
1. 407-412, 414-419 (umaal_single_def mentions == 2, def_with_uses), 467-473.
2. 438 (umaal_is_word_addend: ZEXT of INT32, SHR of INT64 by 32; SAR is a different op, so a signed shift never matches).
3. 432-433 (K.hi guard); the no-overflow half is arithmetic (c1, c2, c3 probed the edge values).
4. 418 (t1 two uses), 444-464 (zw chain, single uses), 480-494 (y shape, def_with_uses(y,1), u == sidx).
5. 467-477.
6. 445, 452, 457, 473 and the helpers umaal_is_hi_shift / umaal_is_narrowing (lval, barrel, btype checks).
7. 503-505 (umaal_value_stable: lval rejected, redefinition and jump targets between the old and new read).
8. 499 (umaal_straight over first..last, first = min(dz, mul), last = max(sidx, dzw, lo)).
9. 426-431 (umaal_imm64: INT64 immediates only), 528-532.
10. 546-551 marks t1, zw, t2, h, z as 2 defs. The mention count of zword's own temp is not updated (it gains the PACK64 read); nothing was found that can use it, see Open.

**Tried.**  All verdicts "same" (no hit); the rewrite ran in every file below (97 to 106 of 129 lines).
- out/b3.c, b4.c: the 64x64->128 `wide()` shape with a constant high word of l and low word of r, two addend orders, 9x9 edge inputs.
- out/c1.c .. c8.c: K.hi = 0xFFFFFFFE with carry (z = 0xFFFFFFFF), K.hi = 0xFFFFFFFF (rejected, c3 "missed" only because it correctly bails), y = zw + x with x variable and literal (yk + khi fold), zext(lo32(zw)) chain.
- out/d1.c: operands a, b changed between product and addend (f1), z changed after its ZEXT (f2), z from SHR #32 (f3), t2 or t1 with extra readers (f4, f5): the guards at 503-505 and the use counts fire, results equal.
- out/e1.c: a join between product and addend, a branch changing a, b (f2), a literal multiplicand, a loop carrying z (f4), zw and h read twice.
- out/g1.c: six constant pairs (1, 0x80000000, 0xffffffff, 0 ...), and three chained rewrites in one function (second chain consumes lo32(t2) of the first).
- out/h1.c: z = a, z = b, a == b, z computed from a and b, z = SHR of a.

**Open.**
- The mention count of zword's temp after a rewrite (condition 10): only a later match at a lower index consuming that temp as single-use could be fooled; none seen.
- Never exercised: the rejections at 436, 439, 446, 451, 471, 474, 484, 494, 500 (only reached by shapes the front end does not produce here).
- The emitter side (PACK64 with a literal word, UMAAL with literal multiplicand) ran fine in c/e/f/h files but is not this function.
- Shapes in which S sees (u32)(t2>>32) via an ASSIGN/ZEXT pair are not matched at all (out/a1..a4.c "missed" at 477); this is a missed optimisation, not a bug.

## `umaal_try`

- hash: 147368d5e9
- status: draft
- report: umaal-value-stable-ignores-address-taken-param.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a 64-bit ADD of a UMULL product and one or two zero-extended words (ZEXT or SHR #32), it rewrites the ADD into one UMAAL (dest = a*b + lo(accum) + hi(accum)), turning the product and the word extractions into NOP, or into a PACK64 of the two words for the two-addend shape, with a single narrowed SHR kept.

**Needs.**
1. The ADD is a plain 64-bit register ADD (no barrel shift, dest not an lvalue) whose operands are single-def, single-use temps defined before it.
2. The product is a UMULL with non-lvalue operands, the addends are ZEXT from 32 bits or a logical SHR by 32 of a 64-bit value; the sum cannot overflow 64 bits (it cannot: (2^32-1)^2 + 2(2^32-1)).
3. Between the earliest rewritten instruction and the ADD there is no label, branch or other control flow (the fused op executes exactly where the ADD did).
4. The UMULL operands a, b have the same value at the ADD as at the UMULL (no redefinition by dest, no change through memory, call or alias of an address-taken PARAM/VAR).
5. The addend values (ZEXT source, SHR dest, truncation source) have the same value where they are now read (the ADD, or the PACK64 slot): same as 4.
6. The truncation shortcut (ASSIGN 32 <- 64 vreg read as its low word) reads a value unchanged up to the new read point, and the ASSIGN has one use.
7. Two-addend shape: the PACK64 goes in the latest of z1, z2, inner; when that is a SHR it is moved into the inner ADD's slot, so its source must be unchanged in between; z1 < inner always, so z1 is never the slot.
8. A narrowed SHR dest gets the 32-bit type and the live interval is_llong is cleared; the dest is a temp with one use.
9. The census (def/use counts) is still right for the instructions examined after earlier rewrites in the same pass.

**Checked by.**
1. umaal_try 205 (umaal_is_add64, umaal_single_def: mentions == 2, def before use) and 209-222 (umaal_split, inner shape).
2. umaal_is_umull 128-135, umaal_is_word_addend 113-126; no overflow by arithmetic.
3. 235 umaal_straight (control-flow hazards of [first, i], first = min of all rewritten instructions, 230-234); umaal_value_stable also rejects any jump target after `from`.
4. 237 umaal_value_stable(a, b): handles labels and dest-vreg redefinition and lvalue operands (66). NOTHING for a change through memory or a call of an address-taken PARAM/VAR vreg: bug umaal-value-stable-ignores-address-taken-param.md.
5. 243, 261 umaal_value_stable: same gap as 4 (same report).
6. umaal_through_trunc 160-179: single def, ASSIGN with 32-bit dest and 64-bit non-lval vreg source, umaal_value_stable(src, d, read_at): same gap as 4.
7. 264-271 (inner < z2 and umaal_value_stable(src, inner-1, z2)); z1 < inner by single-def ordering. umaal_value_stable gap again for the SHR source.
8. 199 and 250 umaal_narrow_shift; umaal_single_def ensures a temp with one use.
9. umaal_try_const_carry marks touched temps ndefs=2 (not umaal_try); umaal_try itself does not update the census: NOTHING. Argued: later matches are at lower indexes and examine only defs earlier than themselves, which a match changes only into NOP/PACK64 of its own single-use temps.

**Tried.**
- 9: p1-p4, r4 (carry chains, x = a*b + lo(x) + hi(x) in place, loops redefining a, b, x): same.
- 3: s2 (if, loop, switch between product and addend): same (rejected by umaal_straight).
- 4/5 with a redefinition by a dest (p4 f1-f5, r3 f1/f2/f4): same.
- 4/5 with a store through a pointer to a VAR (s1 f5, s3 locals address-taken): same, those operands are lvalues or the pass does not fire (only 36 of 86 lines ran).
- Constants as addends 0xFFFFFFFF, 0x80000000 (r1): same, but the pass did not fire on constant shapes (39 lines).
- 7 with the SHR source redefined between inner and z2 (r3 f1, f2, f4, f6): same.

**Open.**  Weak: the two-addend `moved` branch (lines 267-295) ran in few programs (p2 f3, r3 reached only the return 0); 232-238 (an addend computed before the product) and 249 (truncation shortcut in the single shape) were never reached by a fusing program. Nothing found for the condition that a PARAM address-taken read through the ZEXT's non-lvalue source in the two-addend shape (the bug is expected there too, r2_3 hits with `b`). UMAAL codegen overlaps (dest equal to source) not reviewed here.

## `ra_fuse_umaal`

- hash: bcd6b610af
- status: draft
- report: umaal-value-stable-ignores-address-taken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Fuses a 32x32 UMULL plus one or two word addends into UMAAL (also the constant-carry shape), then narrows to INT32 every single-use `SHR #32` that is read as a word; returns the number of changes.

**Needs.**
1. The target has UMAAL.
2. The product and each addend replaced have no other reader.
3. The multiplicands and addend words have the same value where UMAAL/PACK64 reads them, on every path.
4. No label or control flow lies inside the rewritten range.
5. Each addend is a zero-extended 32-bit value (ZEXT of a word, or SHR #32 of a 64-bit value).
6. In the constant-carry shape, moving the carry from t1's high half into the product's high half neither wraps nor changes the sum.
7. Matches made later in the reverse walk do not rely on census entries made stale by earlier rewrites.
8. A narrowed SHR has exactly one reader, and that reader uses only the low word.
9. No instruction carrying a barrel shift is rewritten or narrowed.
10. Every operand slot that can name a TEMP is counted by the census.
11. An instruction that changes a vreg names it as its dest where this pass runs.

**Checked by.**
1. 590
2. 53 (mentions == 2), 340 (ndefs and use count), 467-477
3. 63-80, called at 199-200, 237, 243, 261, 268, 174; address-taken PARAM: NOTHING (open report)
4. 85-101, 71; at 235, 495-500
5. 116-125
6. 128/432 (K.hi != 0xFFFFFFFF); UMAAL cannot overflow 64 bits (a*b + two words); readers of both halves fixed by 467-490
7. 546-550 (const carry); for umaal_try, the op tests of the rewritten quads; 612-613 recensus before narrowing
8. 627 (single def, two mentions), 624-625, 628
9. 617, 107, 120, 131, 365, 379
10. 29-35 (MAC, indexed, SELECT)
11. regalloc_post.c: ra_load_postinc_fuse creates the post-increment forms only after this pass; ASM_OUTPUT showed a dest in the dump

**Tried.**  All judged "same" (not guarded by that alone):
- redef.c: multiplicand or addend changed between UMULL and ADD by ++, load, `+=`, asm output; 64-bit source of an addend rewritten.
- post.c: loops with pointer walk and carry chains, multiplicands reassigned each iteration.
- carry.c: constant-carry shape with boundary K, z, a values, folded and unfolded y literals, source changed between.
- shr.c: narrowed SHR read by store, call argument, divide, compare, ZEXT, second multiply; two SHR addends.
- pinc.c: pointer used as multiplicand and then post-incremented (increments are still explicit ADDs at this pass).
- join.c: conditional redefinition of an addend source, truncation read through, chained multiply-accumulate.
- goto.c: computed goto and switch into the range, constant multiplicand and addend, complex halves as addends.

**Open.**
- The address-taken report was not reproduced; nested-function captures were not tried (no host compiler agreement with clang).
- Whether every PARAM/VAR write form has a non-lval dest (line 77 skips lval dests) was only seen for the forms in redef.c.
- setjmp/longjmp between the UMULL and the ADD was not tried.
- Line 591 (target without UMAAL) never ran. Backend lowering of UMAAL and of the narrowed SHR under register pressure was hardly stressed.
- The matchers were not each confirmed in the dumps to fire in every test function (shr.c, join.c, goto.c dumps not inspected).

## `umaal_is_narrowing`

- hash: 65740a4707
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction `idx` is a non-barrel-shifted `ASSIGN` truncating a 64-bit non-lval vreg to `INT32` (`want_zext == 0`), or a `ZEXT` zero-extending a 32-bit non-lval vreg to `INT64` (`want_zext == 1`), with a non-lval destination.

**Needs.**
1. `q->op` matches `want_zext ? TCCIR_OP_ZEXT : TCCIR_OP_ASSIGN` and has no barrel shift (`!tcc_ir_barrel_shift_at`).
2. Destination is non-lval; `src1` (`s`) is non-lval with a valid vreg (`irop_has_vreg(s) && irop_get_vreg(s) >= 0`).
3. `src1` and `dest` have matching scalar btypes (`INT32 -> INT64` for `want_zext`, `INT64 -> INT32` otherwise) and are not `_Complex` (`!is_complex`).

**Checked by.**
1. `umaal_fusion.c:365`.
2. `umaal_fusion.c:365-370`.
3. `umaal_fusion.c:371-372` checks btypes; NOTHING checks `is_complex` (not emitted on `ZEXT` or 64->32 `ASSIGN` truncations).

**Tried.**
- `out/probe.c` (`n_const_carry_both`, `n_const_carry_commuted`), `out/p_signed_narrow.c` (`s_sext_not_zext` does not fuse, `s_zext_neg_i32_cast` fuses safely).

**Open.**  nothing.

## `umaal_is_hi_shift`

- hash: c19fffeb46
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction `idx` is a non-barrel-shifted `TCCIR_OP_SHR` by immediate `32` with non-lval `INT64` source and destination.

**Needs.**
1. `q->op == TCCIR_OP_SHR` (logical unsigned right shift, not `SAR`) and `!tcc_ir_barrel_shift_at`.
2. `dest` is non-lval `INT64`; `src1` (`s`) is non-lval `INT64`; `src2` is immediate `32`.

**Checked by.**
1. `umaal_fusion.c:379`.
2. `umaal_fusion.c:379-384`.

**Tried.**
- `out/probe.c`, `out/p_signed_narrow.c` (`s_sar_not_shr` and `s_shift_31` do not fuse).

**Open.**  nothing.

## `umaal_add_other`

- hash: e9e009e43c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the source operand of `ADD` instruction `q` whose vreg is not `vr`, or `IROP_NONE` if `vr` is not in exactly one non-lval source slot.

**Needs.**
1. `q` is a two-source op (`ADD`) and `vr >= 0` (so `irop_get_vreg(s) == vr` cannot spuriously match a non-vreg operand returning `-1`).
2. If `vr` appears in both slots (`h + h`) or neither slot, `IROP_NONE` is returned.

**Checked by.**
1. `umaal_fusion.c:481-482,489-490,526`: callers pass `umaal_is_add64` instructions and `irop_get_vreg(...)` of a verified `TEMP`.
2. `umaal_fusion.c:391-395` (`m1 == m2` returns `IROP_NONE`).

**Tried.**
- `out/probe.c` (`n_const_carry_both`, `n_const_carry_commuted`), `out/p_signed_narrow.c` (`s_self_add`).

**Open.**  nothing.

## `umaal_census`

- hash: d980f65034
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Computes per-TEMP operand mention counts (`mentions`), saturated definition counts (`ndefs`), and last definition index (`def_idx`) over `ir->compact_instructions[0..c->n-1]`.

**Needs.**
1. `c->mentions`, `c->ndefs`, and `c->def_idx` are allocated for `c->ntemp` entries and zeroed / initialized to `-1`.
2. Every non-NOP instruction's vreg-bearing operand slots (`0..umaal_nops(q)-1`) are scanned within `iroperand_pool` bounds and `TEMP` positions `< c->ntemp` are counted.
3. Only instructions that actually define their `dest` operand increment `ndefs` and record `def_idx` (`STORE_INDEXED` and `STORE_POSTINC` read `dest` as a base address rather than defining it).

**Checked by.**
1. `umaal_fusion.c:557-560`.
2. `umaal_fusion.c:561-573`: skips `NOP`, iterates `0..umaal_nops(q)-1`, checks `vr >= 0 && TYPE == TEMP && POS < c->ntemp`.
3. `umaal_fusion.c:574-584`: checks `irop_config[q->op].has_dest` and `umaal_temp_pos(d)` (which filters out `is_lval`), but does NOT exclude `STORE_INDEXED` or `STORE_POSTINC` (if `dest` is a non-lval `TEMP` base pointer, `ndefs` is over-counted to 2 so `umaal_def_with_uses` conservatively declines, and `umaal_single_def` rejects `d == use`).

**Tried.**
- `out/probe.c` (`n_census_all_ops`), `../umaal_fusion__umaal_nops_15/out/probe.c` (`u_with_nops_ops`).

**Open.**  nothing.

## `umaal_nops`

- hash: 97bb272f06
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the number of operand pool slots of instruction `q` that can hold vreg operands.

**Needs.**
1. Every opcode with a 4th operand (`operand_base + 3`) that can hold a vreg is counted (+1 beyond `has_dest + has_src1 + has_src2`).
2. Every instruction counted has at least `n` allocated slots in `ir->iroperand_pool`.

**Checked by.**
1. `umaal_fusion.c:31-34`: sums `irop_config[q->op].has_dest + has_src1 + has_src2` and adds 1 for `tcc_ir_op_is_mac(q->op)` (`MLA`, `UMAAL`, `FMA`, `FMS`, `FNMS`, `SMLABB..SMLATT`), `LOAD_INDEXED`, `STORE_INDEXED`, `SELECT` (matching all `IROP_A_SLOT3` ops in `op_props.c`). `LOAD_POSTINC`/`STORE_POSTINC` have a 4th `IMM32` offset slot (`config.c` `{1,1,0}` gives 2), never a vreg.
2. `source/ir/irverify.c:72-76`: `vf_shape` verifies `operand_base + ops <= iroperand_pool_count` for valid IR.

**Tried.**
- `out/probe.c` (`u_with_nops_ops`): function containing `MLA`, `LOAD_INDEXED`, `SELECT`, `STORE_INDEXED`, `UMULL` compiled `-O0/-O1/-O2/-Os` cleanly (`umaal` emitted at `-O2`).

**Open.**  nothing.

## `umaal_temp_pos`

- hash: 52e2037f8e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the position index of a non-lvalue `TCCIR_VREG_TYPE_TEMP` operand, or -1 otherwise.

**Needs.**  none beyond the types (returning `-1` safely declines fusion; non-`-1` is guarded by lines 40-44 requiring `!op.is_lval`, `irop_has_vreg(op)`, `vr >= 0`, and `TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP`).

**Checked by.**  `umaal_fusion.c:40-45`.

**Tried.**  none.

**Open.**  nothing.

## `umaal_single_def`

- hash: 6966ac984f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the defining instruction index `< use` of `op` when `op` is a `TEMP` with exactly one definition and one use (`mentions == 2`), else `-1`.

**Needs.**
1. `op` is a non-lvalue `TEMP` within `[0, c->ntemp)`.
2. `op` is mentioned exactly twice in the function (1 def + 1 use) and defined at `d < use` (and not defined twice, e.g., by `STORE_INDEXED`/`STORE_POSTINC` `dest` miscounted in `umaal_census` as a def when `d == use`).
3. `c->mentions` and `c->def_idx` reflect the current IR (`umaal_try_const_carry` updates/invalidates `ndefs`, not `mentions`, for touched temps, while `umaal_try` preserves `mentions == 2` for untouched upstream temps).

**Checked by.**
1. `umaal_fusion.c:52-53` (`umaal_temp_pos(op)` in `[0, c->ntemp)`).
2. `umaal_fusion.c:53-57` (`c->mentions[p] == 2` and `0 <= d < use`; if `d` were `STORE_INDEXED` `dest`, `d` is the second mention so `d == use` or `use` is absent).
3. `umaal_fusion.c:605,613`: `umaal_census` runs before the loop and again before the post-pass; within the reverse loop (`i = c.n - 1; i >= 0`), `umaal_try_const_carry` NOPs `dt1`/`dw1`/`ds`/`dw2` and turns `i` into `UMAAL`, `zz` into `PACK64` so no earlier instruction (`< i`) matches on invalidated temps (`yidx < i` if not folded has `zw = ASSIGN K.hi`, rejected by `umaal_split`).

**Tried.**
- `out/probe.c`, `out/p_const_carry.c`, `out/p_trunc_order.c` at `-O0/-O1/-O2/-Os`.

**Open.**  nothing.

## `umaal_value_stable`

- hash: 7591ee357a
- status: draft
- report: umaal-value-stable-ignores-address-taken-param.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if operand `v` is non-lval and no jump target or redefinition of `v` occurs in `(from, to]`.

**Needs.**
1. `v` is not an lvalue (`!v.is_lval`).
2. No control-flow join (`is_jump_target`) enters in `(from, to]`.
3. `v`'s vreg (if `v` has one) is not redefined in `(from, to)` by a direct dest write, a `STACKOFF` lval write (`irop_dest_defines_vreg`), a `LOAD_POSTINC`/`STORE_POSTINC` pointer update, or a memory write / call / inline asm when `v` is an address-taken or nested-shared `PARAM`/`VAR`.

**Checked by.**
1. `umaal_fusion.c:65-66`.
2. `umaal_fusion.c:71-72` (checks `q->is_jump_target && k > from`, even on `NOP`).
3. `umaal_fusion.c:75-79` checks `!tcc_ir_op_dest_is_lval(ir, q) && tcc_ir_op_dest_has_vreg(ir, q) && tcc_ir_op_dest_vreg(ir, q) == vr` for `k < to`; NOTHING for address-taken/nested-shared `PARAM`/`VAR` across calls/stores/asm (known open bug `umaal-value-stable-ignores-address-taken-param.md`), `STACKOFF` lval dest writes, or `POSTINC` `src1` updates (note: in `out/p_trunc_order.c`, `POSTINC` is not yet formed at `ra:umaal` and `a = ...; v = ...` on params emits `P0 <-- #1 [STORE]` with `!dest_is_lval`).

**Tried.**
- `out/p_trunc_order.c` (`p_mod_local_and_param`, `p_postinc_ptr`): `ra:umaal` declined fusion when `P0` was stored to (`!dest_is_lval` caught it) and `POSTINC` had not yet formed (separate `ASSIGN` + `ADD` caught it).

**Open.**  Known bug `umaal-value-stable-ignores-address-taken-param.md`; `STACKOFF` lval dest / `POSTINC` `src1` not observed before `ra:umaal` in tested cases.

## `umaal_straight`

- hash: 793701521e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if there are no branches, returns, nonlocal exits, or jump targets in `(from, to]` (with `from` itself checked for op hazards).

**Needs.**
1. `from <= to` (if `to < from`, an inverted range is not straight-line).
2. No instruction in `[from, to)` can branch, return, or exit non-locally (`IR_HZ_BRANCH`, `IR_HZ_RETURN`, `IR_HZ_NONLOCAL` except `BUILTIN_APPLY*`, `IROP_A_MAY_BRANCH` on `INLINE_ASM`).
3. No instruction in `(from, to]` is a jump target (`IR_HZ_JOIN` / `IR_HZ_JOIN_END`).

**Checked by.**
1. `umaal_fusion.c:95-98` (if `to < from`, `IR_LEGACY_GAP` only checks `!is_jump_target` at `to`; callers `umaal_try` and `umaal_try_const_carry` always pass `from < to`).
2. `umaal_fusion.c:92-94,99-101` (`IR_HZ_TRAP` and `IR_HZ_ASM` — plus attribute `IROP_A_MAY_BRANCH` on `asm goto` — are excluded from `mask`; `BUILTIN_APPLY*` are in `gaps`; `IR_HZ_BRANCH`, `IR_HZ_RETURN`, `IR_HZ_NONLOCAL` for `SETJMP`/`LONGJMP` are checked).
3. `umaal_fusion.c:101`: `ir_range_safe_except` checks `IR_HZ_JOIN` on `(from, to)` and `IR_HZ_JOIN_END` at `to`.

**Tried.**
- `out/probe.c`, `out/p_trunc_order.c` at `-O0/-O1/-O2/-Os`.

**Open.**  `IR_HZ_ASM` / `IROP_A_MAY_BRANCH` (`asm goto`) excluded from `mask` via `IR_LEGACY_GAP_HZ`; `UMULL`/`ZEXT` have no side effects so moving them past `asm goto` is harmless unless an asm output aliases an operand (covered by `umaal_value_stable`).

## `umaal_is_add64`

- hash: 7fffe3e3b7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction `i` is a 64-bit `TCCIR_OP_ADD` without a barrel shift or lvalue destination.

**Needs.**
1. `q->op == TCCIR_OP_ADD` with no barrel shift (`!tcc_ir_barrel_shift_at(ir, q)`).
2. Destination is not an lvalue (`!tcc_ir_op_dest_is_lval`), and dest, src1, and src2 all have `IROP_BTYPE_INT64`.
3. Not a `_Complex long long` operand (`is_complex == 0`).

**Checked by.**
1. `umaal_fusion.c:107`.
2. `umaal_fusion.c:109-110`.
3. NOTHING (`ADD` is never emitted for `_Complex long long`).

**Tried.**
- `out/probe.c`, `out/p_const_carry.c`, `out/p_trunc_order.c` at `-O0/-O1/-O2/-Os`.

**Open.**  nothing.

## `umaal_is_word_addend`

- hash: fdc1b6214c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction `idx` produces a 64-bit value whose high 32 bits are zero (`ZEXT` from `INT32` or `SHR #32` of `INT64`), without barrel shift or lvalue operands.

**Needs.**
1. `q->op` is `TCCIR_OP_ZEXT` or `TCCIR_OP_SHR`, with no barrel shift (`!tcc_ir_barrel_shift_at`).
2. `dest` is non-lval `IROP_BTYPE_INT64` and `src1` (`s`) is non-lval.
3. For `ZEXT`, `s` is a 32-bit word (`IROP_BTYPE_INT32`, `!s.is_complex`), zero-extended regardless of `s.is_unsigned`; for `SHR`, `s` is `IROP_BTYPE_INT64` and `src2` is immediate `32` (logical unsigned right shift).

**Checked by.**
1. `umaal_fusion.c:116,120`.
2. `umaal_fusion.c:118-120`.
3. `umaal_fusion.c:122-125` (`ZEXT` checks `irop_get_btype(s) == IROP_BTYPE_INT32`; `SHR` checks `irop_get_btype(s) == IROP_BTYPE_INT64 && tcc_ir_op_src2_is_imm(ir, q) && tcc_ir_op_src2_imm(ir, q) == 32`). NOTHING for `s.is_complex` (not emitted on `ZEXT`/`SHR`).

**Tried.**
- `out/probe.c`, `out/p_const_carry.c`, `out/p_trunc_order.c` (and `../umaal_fusion__umaal_is_narrowing_4/out/p_signed_narrow.c` testing `SAR` and `SEXT` rejection).

**Open.**  nothing.

## `umaal_is_umull`

- hash: bb3333675e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction `idx` is a `TCCIR_OP_UMULL` without a barrel shift or lvalue source operands.

**Needs.**
1. `q->op == TCCIR_OP_UMULL` and `!tcc_ir_barrel_shift_at(ir, q)`.
2. Neither `src1` nor `src2` is an lvalue (`!tcc_ir_op_src1_is_lval`, `!s2.is_lval`), and both are 32-bit values (`umaal_try` retypes `ops[1]`/`ops[2]` to `IROP_BTYPE_INT32`).

**Checked by.**
1. `umaal_fusion.c:131`.
2. `umaal_fusion.c:133-134` checks `!is_lval`; `UMULL` is only generated with 32-bit non-struct operands (`source/ir/gen/arith.c:104-121`).

**Tried.**
- `out/probe.c`, `out/p_const_carry.c`, `out/p_trunc_order.c` at `-O0/-O1/-O2/-Os`.

**Open.**  nothing.

## `umaal_split`

- hash: 9931945763
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Splits `ADD` instruction `i`'s two single-def TEMP operands into `*mul` (`umaal_is_umull`), `*zext` (`umaal_is_word_addend`), and `*other`, or sets all to `-1` if either input is not single-def.

**Needs.**
1. Both `src1` and `src2` are single-def TEMPs defined before `i` (`umaal_single_def >= 0`).
2. `d1` and `d2` are partitioned cleanly into at most one `UMULL` (`*mul`), at most one `word_addend` (`*zext`), and any remainder in `*other` (callers require `*other < 0` or `*other` is an inner `ADD64`).

**Checked by.**
1. `umaal_fusion.c:142-146`.
2. `umaal_fusion.c:147-156` (if `d1` and `d2` are both `UMULL` or both `word_addend`, the second lands in `*other`, and `umaal_try:210-223` rejects it).

**Tried.**
- `out/probe.c` (`u1_zext`, `u1_shr`, `u2_zext`, `u2_mixed_moved`, `u2_both_shr`).

**Open.**  nothing.

## `umaal_through_trunc`

- hash: c3a1c8ded6
- status: draft
- report: umaal-value-stable-ignores-address-taken-param.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  If `op` is a single-def `TEMP` defined by an `ASSIGN` truncating a 64-bit non-lval non-complex vreg `src` to `INT32` and `src` is stable until `read_at`, sets `*assign_idx` to that `ASSIGN` and returns `src` retyped to `IROP_BTYPE_INT32`; otherwise sets `*assign_idx = -1` and returns `op`.

**Needs.**
1. `op` is a single-def TEMP defined at `d < use` (`umaal_single_def`).
2. Instruction `d` is `TCCIR_OP_ASSIGN` without barrel shift, `dest` is `INT32`, `src` is `INT64`, `!src.is_lval`, `irop_has_vreg(src)`, `irop_get_vreg(src) >= 0`, `!src.is_complex` (not `_Complex long long`, and not `IROP_BTYPE_STRUCT`).
3. `src` retains its value from `d` to `read_at` with no control-flow join (`umaal_value_stable`).

**Checked by.**
1. `umaal_fusion.c:164-166`.
2. `umaal_fusion.c:168-173` (and `irop_get_btype(src) == IROP_BTYPE_INT64` excludes `IROP_BTYPE_STRUCT`, so `src.btype = IROP_BTYPE_INT32` at line 177 is safe).
3. `umaal_fusion.c:174-175` calls `umaal_value_stable` (which misses address-taken `PARAM`/`VAR` writes: `umaal-value-stable-ignores-address-taken-param.md`).

**Tried.**
- `out/probe.c` (`u1_trunc`), `out/p_trunc_order.c` (`p_sparam64`, `p_spill_pressure`, `p_shr_chain`).

**Open.**  Inherits `umaal-value-stable-ignores-address-taken-param.md` via `umaal_value_stable`.

## `umaal_set_ops`

- hash: a30ac0e736
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends `n` operands from `ops` to `ir->iroperand_pool` and updates `q->operand_base` to the new slice.

**Needs.**
1. `ir->iroperand_pool` has capacity for `n` new entries before adding.
2. `q` is a valid pointer into `ir->compact_instructions` and `n` matches the new opcode's operand count (`3` for `PACK64`, `4` for `UMAAL`, `2` for `ASSIGN`).

**Checked by.**
1. `umaal_fusion.c:183-186`: `tcc_ir_pool_ensure(ir, n)` grows the pool if needed before `tcc_ir_pool_add` loop.
2. `umaal_fusion.c:289,304,514,520,536`: callers pass `(pk, 3)` for `PACK64`, `(ops, 4)` for `UMAAL`, `(as, 2)` for `ASSIGN`.

**Tried.**
- `out/probe.c`, `out/p_const_carry.c` at `-O0/-O1/-O2/-Os`.

**Open.**  nothing.

## `umaal_narrow_shift`

- hash: 684df6d040
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: rewrites

**Says.**  When instruction `i` is `TCCIR_OP_SHR`, narrows its destination operand to `IROP_BTYPE_INT32` and clears `is_llong` on that vreg's live interval.

**Needs.**
1. Instruction `i` is `TCCIR_OP_SHR` with `#32` shift and no barrel shift (so `arm-thumb-alu.c:1632` lowers `INT64 >> #32 -> INT32` as a move of the high word).
2. The destination of `i` has only a single 32-bit consumer (or no consumer reading bits 32..63).
3. `tcc_ir_vreg_live_interval(ir, irop_get_vreg(d))` is non-NULL and `d` has a valid vreg (`>= 0`).

**Checked by.**
1. `umaal_fusion.c:194` checks `TCCIR_OP_SHR`; callers `umaal_try` (via `umaal_is_word_addend`) and `ra_fuse_umaal:628` check `umaal_is_word_addend` (`SHR #32`, no barrel shift).
2. `umaal_fusion.c:250,274,275,627`: callers verify `i` came from `umaal_single_def` (`mentions == 2`, 1 def + 1 consumer reading low word).
3. `umaal_fusion.c:199` calls `tcc_ir_vreg_live_interval` without NULL check (always non-NULL in `ra_fuse_umaal` after liveness setup, `vreg.c:321-344`).

**Tried.**
- `out/probe.c` (`u1_shr`, `u2_mixed_moved`, `u2_both_shr`), `out/p_trunc_order.c` (`p_shr_chain`), `out/p_const_carry.c` (`cc_shr_z_multiuse` stays 64-bit because multi-use).

**Open.**  nothing.

## `umaal_imm64`

- hash: e449dd64bf
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 and stores the 64-bit constant bit-pattern in `*v` when `op` is a non-lval, non-sym immediate with `IROP_BTYPE_INT64`.

**Needs.**
1. `op` is a plain integer immediate (not `is_lval`, not `is_sym`, not floating-point) of width `IROP_BTYPE_INT64`.
2. `irop_get_imm64_ex(ir, op)` returns the exact 64-bit value (including sign-extension of `IROP_TAG_IMM32`).

**Checked by.**
1. `umaal_fusion.c:329`: checks `irop_is_immediate(op) && !op.is_lval && !irop_is_sym(op) && irop_get_btype(op) == IROP_BTYPE_INT64` (excludes `F32`/`F64` whose btypes are `FLOAT32`/`FLOAT64`).
2. `umaal_fusion.c:331`: `irop_get_imm64_ex` handles `IROP_TAG_I64` (raw 64-bit) and `IROP_TAG_IMM32` (sign-extended `(int64_t)op.u.imm32`; TCC only encodes `INT64` literals as `IMM32` when `(int64_t)v == (int64_t)(int32_t)v`).

**Tried.**
- `out/p_const_carry.c` (`cc_basic`, `cc_max_safe_khi`, `cc_wrap_khi`, `cc_fold_y_pos`, `cc_fold_y_neg`).

**Open.**  nothing.

## `umaal_def_with_uses`

- hash: 66793235f0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the defining instruction index of `op` when `op` is a `TEMP` with `ndefs == 1` and `mentions == uses + 1`, else `-1`.

**Needs.**
1. `op` is a non-lval `TEMP` within `[0, c->ntemp)`.
2. `op` is defined once (`ndefs == 1`) and used `uses` times (`mentions == uses + 1`), and `ndefs`/`mentions` were not overstated by `STORE_INDEXED`/`STORE_POSTINC` `dest`.

**Checked by.**
1. `umaal_fusion.c:339-340`.
2. `umaal_fusion.c:340-342` (`ndefs[p] != 1 || mentions[p] != uses + 1`; if `STORE_INDEXED`/`STORE_POSTINC` `dest` miscounted as a def, `ndefs[p]` becomes `2` and conservatively returns `-1`).

**Tried.**
- `out/p_const_carry.c`, `../umaal_fusion__umaal_is_narrowing_4/out/probe.c`.

**Open.**  nothing.

## `umaal_other_use`

- hash: 12867c53fb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the index of the first non-NOP instruction after `def` (excluding `skip`) whose `src1` or `src2` has vreg `vr`, or `-1` if none.

**Needs.**
1. `vr >= 0` is a valid vreg (or if `< 0`, callers never pass `< 0`).
2. Any missed use in `slot 3` (`accum`/`scale`/`cond`) or `dest` (`STORE_INDEXED`/`STORE_POSTINC`) causes `-1` to be returned so callers decline safely rather than mis-rewriting.
3. No use of `vr` precedes `def` when `umaal_def_with_uses` relies on finding all `uses` after `def`.

**Checked by.**
1. `umaal_fusion.c:444,449,456,461,469,476`: callers pass `irop_get_vreg(...)` of a `TEMP` verified by `umaal_temp_pos` / `umaal_def_with_uses`.
2. `umaal_fusion.c:353-355`: only inspects `src1` and `src2`; if the real use is in `slot 3` or `dest`, returns `-1` and `umaal_try_const_carry` returns `0`.
3. NOTHING prevents a malformed/loop-carried pre-`def` mention from satisfying `mentions == 2`, though `ndefs == 1` requires the single definition to precede uses in valid straight-line / reducible code (`umaal_straight` checks the range afterwards).

**Tried.**
- `out/p_const_carry.c`, `../umaal_fusion__umaal_is_narrowing_4/out/probe.c`.

**Open.**  nothing.
