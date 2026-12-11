# source/opt/flat/scalar/bitfield.c

## `tcc_ir_opt_bitfield_insert_to_bfi`

- hash: 9a9bccea9b
- status: draft
- report: bfi-insert-reads-param-after-store-through-its-address.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Rewrites `OR(AND(W, ~F), SHL(V, lsb))` (or `OR(AND(W, ~F), V)` with lsb 0), F one contiguous field the Thumb-2 immediates cannot encode as the clear mask, into `BFI W, V` at the OR, NOPs the AND and the SHL and records lsb/width in `ir->bfi_params[orig_index]`.

**Needs.**
1. The OR is a 32-bit non-lval OR that no jump enters.
2. One operand is a TEMP whose nearest earlier definition is an AND; its src2 is a constant.
3. The constant is the complement of one contiguous field [lsb, lsb+width).
4. The other operand is `SHL(V, c)` with c == lsb, or V with lsb == 0; V is a non-lval vreg different from W.
5. V < 2^width (BFI inserts only the low `width` bits, and V << lsb must not leave the field).
6. The AND result and the SHL result have no other use (their instructions are NOPed).
7. W has the same value at the OR as at the AND: no write to W between them, by a vreg definition or by memory (an address-taken parameter written through its pointer, by a call, a store or asm).
8. V has the same value at the OR as at the SHL.
9. No other entry into the range between the AND/SHL and the OR (label, `goto *p`, switch target, jump).
10. The AND, SHL and OR operate on 32-bit values: no narrowing or widening in the AND/SHL result types.
11. `orig_index` of the OR is inside `bfi_params` and no other converted instruction shares it.
12. The BFI is made before `tcc_ir_barrel_shift_fusion` (it must still see the SHL), and the machine BFI copes with the result register being V's register.

**Checked by.**
1. regalloc.c: run_post_ra_optimizations only at -O1 up; bitfield.c 365 (`is_jump_target`), 367 (`dest_is_lval`, btype INT32).
2. 378-385 (TEMP, AND, nearest def); 388 (`bf_is_const`, which refuses a symbol; `irop_is_immediate_w` refuses an lval immediate, tccir_operand.c:1827).
3. 392-398.
4. 416-446 (shapes, `lsb != lsb_field` at 445); 450 (V != W).
5. 454 (`bf_value_fits_unsigned` -> `bf_possible_bits` 56-119: constants, single-def TEMP at 64, AND-const, SHL/SHR const, UBFX).
6. 458, 460 (`tcc_ir_vreg_has_single_use`, vreg_def_use.c:194).
7. NOTHING for memory writes: 468-491 test only a destination vreg (484). A vreg destination is guarded there. Report: bfi-insert-reads-param-after-store-through-its-address.md.
8. 484 (`value_vr` redefined) and 454 / bf_temp_vreg 49-52 (V is a TEMP: no address-taken variable).
9. 471-478 (jump, jump target, switch table, ijump in the range; a NOP that is a target is not skipped).
10. NOTHING: 367 tests only the OR's btype; the AND's and SHL's btype are not tested (bf_possible_bits tests the btype of the definitions it follows, line 76).
11. 495-498 (table of max_orig_index+1; `tcc_ir_fresh_orig_index`, put.c:148, and `tcc_ir_copy_orig_annotations`, loop_ir_mutate.c:131, for the clones); uniqueness is a convention of the passes that clone, not a line here.
12. regalloc.c:568-571 (order); arm-thumb-alu.c:1951-1960 (`rd == rn` saved in a scratch; not this function).

**Tried.**
- 7: `out/b1.c`, `b7.c`, `b8.c` are judged hit (new bug, see report). Controls `a1`-`a3` (AND result through a VAR: refused at 381), `b4` (address-taken local: lval, refused), `b5` (Thumb gate), `b9` (write after the OR) are same.
- 10: `d1.c` (a 64-bit `a & mask64` cut to 32 bits, two forms), `d2.c` (`signed char` and `unsigned short` W, narrow V) all converted and same; `c1.c`-`c4.c` (`(signed char)` and `(short)` V, which the frontend makes SHL/SAR, so the SAR is the definition and `bf_possible_bits` gives up): same.
- 5: `h2.c` (V wider than the field: `& 0x1FF` with an 8-bit field; shift 5 or 3 against a field at 4; `& 0x3F` narrower) and `h4.c` (V from `v >> 3`, `v & 0xFF` of an int, `signed char` parameter): same, `h2` stops at 446 and 455 where it should.
- 4, 5: `h1.c` (V computed from W itself, by `>> 24` and `>> 8`; `v >> 28` into a field at bit 28): converted, same.
- 8, 9: `h3.c` (V and W redefined between: `w = u` after the AND; two chained inserts in one variable), `g3.c` (the same insert in the two arms of an if, different masks): same.
- 6: `e1.c` (an asm input with `"0"(w & M)` next to the same expression in the OR): the asm input is a separate `ASM_INPUT` use and the two ANDs were not shared, so it does not test a shared AND; same.
- 11, 12: `g2.c` (8-iteration loop with a different mask per iteration, unrolled; four chained inserts in one word) and `g4.c` (five inserts with ten live values, spills) converted and same. `g1.c` (stack parameters as W and V) did not convert (stopped before 421): the operands are lvals.

**Open.**
- The AND's and SHL's btype (10) were not tried with a result type narrower than 32 bits; the frontend gives 32-bit ones in every program I wrote, and I could not make the flat IR carry an INT8/INT16 AND.
- 11: no test with an OR cloned by a pass that keeps the `orig_index` (licm.c:2095 copies it) and whose clones get different masks.
- An asm output that writes W between the AND and the OR (ASM_OUTPUT has a dest, line 479) and a `goto *p` / `asm goto` label inside the range (9): not made as a valid program, because the AND result must be a TEMP and so the range lies inside one C expression; a label cannot be jumped into a statement expression.
- The reproducers rely on the unspecified order of the operands of `|` (the AND first); the judge and all hosts agree, but it is the reason no variant with a plain store (it would be undefined behaviour) exists.
- The fix suggested in the report was not built or run.

## `tcc_ir_opt_bitfield_insert_extract`

- hash: 66a14e3ab9
- status: draft
- report: bf-extract-join-temp-other-def.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Returns the number of SHR/AND instructions it turned into a copy of the inserted field value: `((V << s) | low) >> b`
(and `(OR << a) >> b`) becomes `V` when `low` has no bit in the field window and `V` fits the field, and `(A | B) & m`
becomes the operand whose bits all lie inside `m`.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The instruction rewritten writes a 32-bit integer temporary.
2. The OR the chain ends in is the definition that reaches the SHR/AND on every path; the chain may run through copies and
   through one outer SHL.
3. The bit bounds computed for the OR's two operands are true bounds of the values those operands hold at the OR.
4. SHR shape: the operand taken as `low` has no bit inside the field window. AND shape: `lowpart` has no bit outside the
   mask and `other` has no bit inside it.
5. The operand taken as `high` is `V << s_eff` with exactly that shift, or `V` itself when `s_eff == 0`.
6. `V` holds no bit above the field width `w`.
7. The shift amounts are in 1..31, `w` is in 1..31, the mask is neither 0 nor `0xffffffff`.
8. The OR and the outer SHL are computed in 32 bits: the window arithmetic assumes the bits above 31 are dropped.
9. The copy source can be written as a 32-bit vreg or a plain immediate.
10. The copy source (`V`, or `lowpart`) is not written again between the OR and the rewritten instruction, which reads it
    there.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or
NOTHING.

1. 184-188.
2. NOTHING. `bf_real_def` (150-167) takes the nearest definition before an index and follows copies; nothing asks whether
   it is the only one or reaches the use. Report: bf-extract-join-temp-other-def.md.
3. 56-119: one definition only (64), 32-bit destination of the defining instruction (76), the shapes AND/SHL/SHR/UBFX
   (79-119), a copy is followed (73-74).
4. 250-251 and 310-315.
5. 254-275.
6. 277-278, through `bf_value_fits_unsigned` 122-131.
7. 204-208, 229-239, 270-273, 299-300.
8. NOTHING. The btype of the OR and of the outer SHL is never read.
9. 134-148.
10. 64, for every operand `bf_possible_bits` reads, which includes the copy source in both shapes. See Open.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 2, reported: `out/m1_join_shr.c` (hit) — a `?:` whose join temporary has two definitions; the pass followed the join
  copy into one arm's OR and dropped the other arm. `out/m2_join_and.c` (hit) — the AND shape. `out/m3_join_outer.c`
  (hit) — behind the outer SHL, so line 210 takes the wrong definition. `out/t6_outer_iv.c` (hit) — both arms are ORs.
- 8: `out/p64_highhalf.c` and `out/p64b_inline.c`, dumped, not judged. A 64-bit OR whose operand is a 32-bit temporary
  with a sign-extended high half, behind a 64-bit outer SHL. tcc builds the 64-bit values from two 32-bit halves, so the
  OR's operands are themselves ORs or VARs and 117 (or 51) refuses them; the pass never saw the shape. Not reached, so
  the condition is still unguarded.
- Controls judged **same**: `out/g1_control.c` (86 of 110 lines ran) — a struct copy with one bitfield poked and read
  back; the two-shift fold fires and is right, and the fold of the field at bit 0 is rightly refused.
  `out/b2_bf_join.c` (70 of 110) — a `?:` between two bitfield reads behind an AND: the join temporary is the OR's
  operand, so 64 refuses. `out/r6_join_two_or.c` (35 of 110) — two OR arms behind an AND, operands are VARs, refused at
  51. `out/w1_shr64src.c` (40 of 110) — `((v << 31) | low) >> 31` with an unbounded `low`, refused at 248.
- `out/m4_loop_zero.c`, dumped, not judged: a loop that may run zero times, the OR inside it and the extract after it;
  the extract's source is a VAR, so the pass does not look at it. The loop form of condition 2 is therefore untested.

**Open.**  What was not looked at or is not clear; or nothing.

- Condition 8 has no line and no program in which it is false: I could not make tcc emit a 64-bit OR or outer SHL whose
  operands are 32-bit temporaries or constants.
- Conditions 3 and 10 rest on `tcc_ir_vreg_has_single_def` (vreg_query.c:31), which counts only quads with a destination
  slot; a definition in STORE form may not be counted (see docs/bugs/stackoff-indexed-base-cse-counts-no-store-def.md).
  I did not build a program for that.
- `bf_possible_bits` follows copies recursively (73-74) with no depth limit; a chain of thousands of copies could
  overflow the stack. Not tried.
- The UBFX bound (102-116) was read, not attacked: its decoding of the packed parameter agrees with ir/irexec.c:2570.
- `out/` also holds 31 programs left by an earlier attempt at this function; I judged four of them (t6, r6, b2, w1) and
  read the rest only as shapes.

## `bf_const_u32`

- hash: 47815bdf90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the low 32 bits of op if it is a non-symbol immediate, else 0.

**Needs.**  none beyond the types

**Checked by.**  trivial (bitfield.c:32)

**Tried.**  trivial

**Open.**  nothing

## `bf_is_const`

- hash: bdb93dd8e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if op is a non-symbol immediate.

**Needs.**  none beyond the types

**Checked by.**  trivial (bitfield.c:43)

**Tried.**  trivial

**Open.**  nothing

## `bf_temp_vreg`

- hash: a39dcf5aa9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the vreg of a non-lval TEMP operand, else -1.

**Needs.**  none beyond the types

**Checked by.**  trivial (bitfield.c:48-52); a -1 only makes callers skip

**Tried.**  trivial

**Open.**  nothing

## `bf_value_fits_unsigned`

- hash: 60d6a4a0c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if op is known to be < 2^bits, using bf_possible_bits at before_idx.

**Needs.**  1. bits>=32 is always true (values are 32-bit)
2. pb is a superset of the bits the value can have at before_idx
3. no sign extension hidden behind an ASSIGN chain

**Checked by.**  1. line 126. 2. bf_possible_bits: consts exact, TEMP only single-def (line 64) and only INT32-dest defs (line 76); AND/SHL/SHR/UBFX masks are supersets. 3. NOTHING (bf_possible_bits ASSIGN case line 73-74 does not look at dest btype).

**Tried.**  3: p1.c cast chain (x&0xff)->signed char->unsigned into a 12-bit field, p2.c 64-bit and loop-redefined sources: judge 'same' (the cast is not emitted as a typed ASSIGN, or the narrow path was not reached).

**Open.**  ASSIGN chain through a narrower-typed vreg with sign extension not constructed; bits>=32 on a 64-bit value not examined.

## `bf_make_copy_src`

- hash: e0cfcafd4d
- status: draft
- report: bf-extract-join-temp-other-def.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the operand for ASSIGN replacing a rewritten instruction: immediate as is, else a non-lval vreg re-typed INT32; 0 for sym immediates, lvals, no vreg.

**Needs.**  1. v still holds the same value at the rewritten instruction (not redefined between the use at its definition and i)
2. a 64-bit v is read as its low word
3. non-TEMP vregs (variables) allowed

**Checked by.**  1. NOTHING here; callers at 277/318 rely on the shape of the chain (open report bf-extract-join-temp-other-def covers multi-def). 2. fine on ARM (low word). 3. NOTHING.

**Tried.**  1: p2.c g() redefines v after the insert; bf_make_copy_src never ran (fold not taken), so nothing proven.

**Open.**  A variable (non-TEMP) vreg redefined between the SHL/OR and the extract was not got to reach the fold.

## `bf_real_def`

- hash: b6913b96f6
- status: draft
- report: bf-extract-join-temp-other-def.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows ASSIGN copies of a TEMP backwards (max 64 steps) and returns the index of the first non-ASSIGN defining instruction, or -1.

**Needs.**  1. the def found is the one reaching the use on every path (single def per hop)
2. an ASSIGN with lval source ends the chain
3. before_idx narrows each hop

**Checked by.**  1. NOTHING (uses nearest def only, no single-def test; this is the open report). 2. line 162. 3. line 165.

**Tried.**  1: p2.c loop-redefined temp: judge 'same'; no new condition beyond the report.

**Open.**  Other-arm definition on the join is reported; non-join case not distinguished.

## `bf_thumb_modified_imm_ok`

- hash: 258f1581b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if imm is a Thumb-2 modified immediate (00XY00XY, XY00XY00, XYXYXYXY, 8-bit, or rotated 1bcdefgh); callers skip those.

**Needs.**  none for safety: a wrong yes only skips an optimisation, a wrong no only uses BFI

**Checked by.**  patterns checked by hand: lines 337, 339, 341, 343, 345-350 (j 0..23 covers rotations of the top set bit with 8-bit window; j=24 is the <=0xff case)

**Tried.**  p1.c, p2.c ran it.

**Open.**  cannot cause a miscompile; mismatch with the real encoder only affects code size

## `bf_possible_bits`

- hash: 4b3ecae6ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 and a mask `*out` of bits that may be set in an operand (a constant, or a single-def TEMP traced through ASSIGN, AND-with-const, SHL/SHR-by-const, UBFX), else 0 for "unknown".

**Needs.**
1. The mask is a superset of the bits the operand can have, at the width the caller uses it (32-bit).
2. An immediate is read at the width and signedness the user sees (not sym, not truncated 64-bit).
3. The operand is a plain value read (not lval/deref, no narrowing or extending read of the vreg).
4. The vreg has exactly one def, and that def is the one reaching the use (not a use before a loop-carried def).
5. Through ASSIGN, the dest width/sign does not change the value (ASSIGN has no btype check before it recurses).
6. The def's op computes in 32 bits (dest btype INT32) so the mask means what it says.
7. SHL/SHR: SHR is logical, shift count in 0..31, else unknown.
8. UBFX: width decoding (0 means 8) matches the emitter; lsb is ignored (fine for a superset).
9. before_idx is the use's index.

**Checked by.**
1. 58-59, 96, 112 construct a superset for each case; no test of the width of the ASSIGN dest (see 5).
2. 32-34: immediate and not sym; (uint32_t) cast truncates a 64-bit pool constant, which is only right if the caller is 32-bit (callers: bitfield.c:129, 248, 308, 312, 412; the ones that gate on INT32 are the OR dest at line 363 only, the extract pass (lines 190-330) was not checked for an INT32 gate on the SHR/AND).
3. 48-49 reject lval; narrowing reads are done by explicit SHL/SAR ops in the IR (seen in dump), which fall into `default` -> 0.
4. 64 (single def), 66 (def before before_idx via vreg_def_use.c:170-171).
5. NOTHING (line 73-74 recurse without looking at the ASSIGN dest btype).
6. 76 (after the ASSIGN case).
7. 94 (range), SHR logical only (SAR is a separate op, falls into default).
8. 109-111 matches the comment in tccir.h; not checked against the emitter.
9. callers pass the def_or / and_idx / i, not read here.

**Tried.**
5: a 64-bit ASSIGN source and 64-bit versions of the extract fold (b1.c, b2.c, c3.c): either missed or same.
3/1: signed char / short narrowed values in the low part of an OR (a1-a3.c, b3.c): IR uses SHL/SAR, the fold never reached the function (missed).
1: shifts and masks as the "other" operand in the AND-of-OR fold (e1.c): missed; e2.c ran 5 lines only.
1: BFI insertion with value from AND, SHR, ternary, loop-redefined value, bitfield struct stores (c1.c, c2.c, c3.c, e3.c): same, lines 59, 65, 68, 74, 84-86, 100-102, 106-118 never ran.

**Open.**
Weak: the code hardly ran. ASSIGN recursion (74), AND with constant in src1 (84-86), the SHL/SHR case (91-102) and UBFX (106-118) were never executed by any program. UBFX is probably produced after the bitfield pass. Need 5 (ASSIGN to a narrower or 64-bit dest) never reached. The extract-fold (insert_extract) is never reached by the C shapes I wrote (the SHR source is usually a VAR, not a TEMP). Note two open reports (bf-extract-join-temp-other-def.md, bfi-insert-reads-param-after-store-through-its-address.md) concern the callers, not this function.
