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
