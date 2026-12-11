# source/opt/flat/scalar/branch.c

## `setif_window_fuse`

- hash: a161b81802
- status: draft
- report: setif-window-fuse-eq64-sbcs.md, setif-window-fuse-join-nop-target.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `CMP; SETIF/SELECT 1:0; window and copies; TEST_ZERO or CMP #0; JUMPIF ==/!=` to a JUMPIF on the first CMP's condition, NOPs the boolean chain, and returns the number of fusions.

**Needs.**
1. The SETIF/SELECT reads the flags of that CMP, and no jump enters between them.
2. No branch, listed or hidden, enters (SETIF, JUMPIF].
3. The test reads the SETIF value: each link copies the previous carrier, and nothing in the window redefines one.
4. Carriers have no other reader, are not address-taken or volatile, and are never written through.
5. No window instruction changes APSR in the emitted code.
6. The backend lowers the CMP so the flags are right for the new consumer, wherever that consumer now sits.
7. No later instruction reads the flags of the removed TEST_ZERO / CMP #0.
8. The SELECT arms and the JUMPIF token give the right polarity.
9. Carrier width: truncation by a copy keeps 0/1; no 64-bit carrier.

**Checked by.**
1. 983-991
2. 1009, 1092-1093 (flag only; known report setif-window-fuse-join-nop-target.md)
3. 1036-1039, 1049-1055
4. 1085-1097
5. 1056, 855-883 (IROP_A_FP, BOOL_OR/BOOL_AND are not refused)
6. NOTHING (new bug setif-window-fuse-eq64-sbcs.md)
7. NOTHING
8. 968-972, 1107-1113
9. 1000, 1027, 1037-1039

**Tried.**
- 5: float add/mul/div in the window: soft-float ops are calls and the walk declines; with the FPU, `vadd.f32` leaves APSR alone (read in disassembly, f4.c).
- 5: 64-bit shifts, multiply, logic, negate, 32-bit div/mod, far-offset store (w1.c): same. BOOL_OR/BOOL_AND set flags in the backend, but no code that creates them was found by grep.
- 7: switch on a boolean, with case ranges (s1.c): same, and the fusion lines did not run, so this is weak.
- 2: computed goto and asm goto into the window (c1.c): same, nothing fused, so this is weak.
- 3, 4: copy chains, loop-carried and multiply-defined carriers (l1.c): same.
- 6: cmp-to-zero after SUB/ADD/AND (z1.c): same, nothing fused (codegen.c:3227 limits that peephole to EQ/NE).
- 64-bit `==`/`!=` with a store in the window (eq64.c): hit at -O1/-O2/-Os, the backend falls back to `cmp; sbcs`:
  setif-window-fuse-eq64-sbcs.md.

**Open.**  Lines 1109-1110 (the `!=` jump) never ran in the coverage seen. Condition 7 was not shown reachable or unreachable. The SELECT form of line 963 was not targeted. The x86_64 backend was not looked at.

## `ir_branch_zero_return`

- hash: 0b0b5b83d9
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  In a function without a computed goto, a switch table or an `asm goto`, for every window
`v = SETIF | SELECT(1,0)` immediately followed by `TEST_ZERO v` or `CMP v,#0` and then by a `JUMPIF ==`/`!=`
whose zero arm is `RETURNVALUE v` reachable only along that arm, it rewrites that return to
`RETURNVALUE #0` and returns the number of rewrites.

**Needs.**
1. The test compares v with zero: for `CMP`, src2 is a plain immediate 0.
2. v is a vreg read as a value (not memory through it), 32 bits or narrower.
3. The JUMPIF consumes the flags that test set: it is the next non-NOP after the test, and no jump lands on it or between them.
4. The JUMPIF's condition is `==` or `!=`.
5. The instruction the pass picks is the arm on which v == 0 (`==` takes the jump target, `!=` the fall-through).
6. That instruction is a `RETURNVALUE`.
7. The return reads the same vreg as the test, at the same width.
8. No instruction on the path from the test to the return redefines v.
9. v cannot be written through its address between the test and the return.
10. The return's read of v is not a volatile access.
11. No jump other than the JUMPIF itself (`==`), and no jump at all (`!=`), reaches the return directly or through a run of NOPs.
12. Control cannot fall into the return from the instruction before it.
13. No edge into the return other than a JUMP/JUMPIF or a fall-through: no computed goto, switch table or `asm goto` anywhere in the function.
14. (Required by the pass, not needed for the result to be right.) v is 0/1: the instruction before the test is a SETIF, or a SELECT with arms 1 and 0, that defines v.

**Checked by.**
1. 1134-1136 for `CMP`; NOTHING for `TEST_ZERO` — the op ignores src2 by definition, so no program can make it test anything else.
2. 1125-1126.
3. 1140 (`paired_prev(ji) == i`).
4. 1142-1143.
5. 1145.
6. 1149.
7. 1152-1153.
8. NOTHING.
9. 1132 (`li->addrtaken`).
10. 1132 (`li->is_volatile`).
11. 1163-1174.
12. 1155-1162 for `==`; for `!=` 1148 makes the previous non-NOP the JUMPIF itself, so the check is not needed.
13. 1117.
14. 1127-1130.

**Tried.**
- Need 1, TEST_ZERO: no program can make it test a non-zero value; `irexec.c:2444` forces src2 to 0 and `arm-thumb-alu.c:2578` emits `CMP src1,#0`. The TEST_ZERO path itself ran in q4, b1, b7, b8, c4, c7, d3, f1, f3, f4 — all "same".
- Need 1, CMP: a4.c (`CMP T,#1`) and b6.c (`CMP T,P2`) form the whole window and are refused at 1136; b2.c, d1.c and e10.c (`CMP T,#0`) pass 1134-1137 and are refused later. All "same".
- Need 2: c3.c (`long long v`) is refused; a5.c (signed char, unsigned char, short, unsigned short) fires and is "same" with 47 of 62 lines run.
- Need 3: no program can put a flag-setting instruction or a label between the test and the JUMPIF; 1140 ran in every program that formed the window.
- Need 4/5/6: b2.c reaches 1148 and is refused at 1150 (the arm holds a copy, not a return); d2.c is refused at 1152.
- Need 7: a5.c and c4.c (`_Bool`) fire with matching widths; b5.c (narrow PARAM) never forms the window.
- Need 8: q4.c, b7.c, b8.c, c4.c, c7.c, d3.c, f1.c, f3.c, f4.c reach the return with only NOPs between it and the test and are "same"; d1.c and e10.c do the same on the `!=` arm. Nothing can be put in between, because 1145 fixes the fall-through at `ji+1` and 1148 takes the first non-NOP at or after the target.
- Need 9/10: a6.c and c5.c (address of v taken) and c2.c (volatile v) are refused at 1132-1133; all "same".
- Need 11: q4.c (`goto` before the test), d1.c (a second JUMPIF onto a NOP in front of the return, `!=` arm) and e10.c (a second JUMP onto the return, `!=` arm) reach 1163-1174 and are refused; d1.c and e10.c ran 47 of 62 lines, "same".
- Need 12: c1.c (a call in front of the return) runs 1161-1162 and is refused, 39 of 62 lines, "same".
- Need 13: a1.c (computed goto), a2.c and c6.c (switch table) and a3.c (`asm goto`) all bail at 1118; the judge calls them "missed" because only 10 of 62 lines ran, which is exactly the bail.
- Need 14: b3.c, b4.c, c5.c, c8.c, d7.c, e5.c, e8.c, f2.c never form the window (a phi copy or an ASSIGN sits between the SETIF and the test or between the JUMPIF and the return) and are refused at 1128-1130; "same" or "missed".
- Full rewrite path: b7.c (49 lines), c4.c (51), b8.c (48), c7.c (48), d3.c (48), f1.c (48), f4.c (47), f3.c (46) all reach 1175-1176 — all "same".
- No program stopped the compiler with an internal error; 36 programs were judged, 0 hits.

**Open.**
- 1140 trusts `is_jump_target`. `compact_nops` re-derives it from the JUMP/JUMPIF targets (`compact_nops.c:181-190`) and 1117 removes the two kinds of edge it does not model, so it can only be wrong if some earlier pass adds a jump without marking its target; no such program was found.
- `tcc_ir_op_dest_imm32` is `irop_get_imm32` (`tccir_operand.c:2119`), which returns `op.u.imm32` without looking at the tag. A jump whose dest were not an IMM32 would give a garbage target at 1145 and 1168. No jump in this IR has such a dest.
- The pass is stricter than it needs to be: 1127-1130 (v must come from a SETIF/SELECT), 1125-1126 (INT64 refused) and 1131-1132 (a live interval must exist) are not needed for the rewrite to be right, since the arm's own condition already gives v == 0. That is a missed optimisation, not a defect.
- `IR_FN_SWITCH_LOAD` is not excluded at 1117, but it is a memory read and not a branch (`op_props.c:120`, `tccir.h:220-231`), so it adds no edge into the return.
- Not reviewed: nothing in `branch.c` outside 1113-1179 and the two helpers `paired_prev` (719-733) and `setif_window_condition` (942-958), which were read in full.

## `branch_fold_test_zero`

- hash: d36d2be39a
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Six flat generators in source/opt/flat/scalar/branch.c (run through run_gens, first generator that returns >0 wins per instruction): branch_fold_test_zero and branch_fold_cmp turn a constant TEST_ZERO / CMP followed by JUMPIF into JUMP or NOP; setif_branch_fuse turns CMP, SETIF, [copy], TEST_ZERO, JUMPIF into CMP, JUMPIF; setif_branch_remat redoes a CMP at every later branch on its SETIF result and deletes the SETIF; setif_xor_invert turns SETIF + `XOR #1/#0` into one inverted/plain SETIF; bool_call_norm turns `CALL _Bool f -> T; CMP T,#0; SETIF !=` into a copy.

**Needs.**
1. (fold_test_zero, fold_cmp) The JUMPIF found is reached only from the folded compare: no label on it or on a NOP between.
2. (fold_test_zero, fold_cmp) The JUMPIF is the only reader of the folded flags: a second JUMPIF, SETIF or SELECT after it would read stale flags once the compare is removed.
4. (fold_test_zero) The SETIF folded after a not-taken JUMPIF is not a jump target and has no label NOP in front of it; its token maps to the right constant.

**Checked by.**
1. NOTHING for fold_test_zero (73-98 never test jump_q->is_jump_target nor NOP labels); fold_cmp (146-150) the same.
2. NOTHING for fold_cmp (162-170 leave a later SETIF/JUMPIF untouched); fold_test_zero partly: 109-131 folds only the first SETIF after the JUMPIF, a second SETIF/JUMPIF is not looked at.
4. branch.c:113 (is_jump_target of the SETIF itself); NOP labels between JUMPIF and SETIF (109) are not tested.

**Tried.**
- 1/2 (fold_test_zero, fold_cmp): m1.c (`j && (a*0)`, `j || ...`, `if (...)` shapes, 64-bit): wrong at -O1/-O2/-Os, but only through the known bug cmp-setif-fold-ignores-second-setif (cmp_expr_fold, const_prop_tmp); with those two passes disabled the judge says same. Not a new bug. m2.c, c1.c shapes with always_inline constants: same (the compare folded but no second flag reader exists at that stage).
- 4: a2.c, a3.c, c1.c, m2.c h(): same.

**Open.**
- Flag readers after a folded compare (2): from C the only shape I found (CMP; SETIF; SETIF, 64-bit `&&`) is the known bug, fixed in other passes; the fold passes here have no check of their own.
- Individual generators cannot be switched off with TCC_DISABLE_PASS (run_gens does not look at the name); only the pipeline pass "setif_fuse" can, so "same" was shown with dumps (first setif_fuse block changed), not with A/B.
- Weak: the judge cannot count lines for OPT_GEN_FLAT, so "same" proves only that the output agreed; helpers only read (evaluate_compare_condition's body in another file, invert_cond_token only partly: 0x94-0x95, 0x9c-0x9f, 0x92-0x93 seen).
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/branch.c:branch_fold_test_zero` and `TCC_DISABLE_PASS=gen:branch_fold_test_zero` work, so the "same" verdicts above can be re-judged per generator.

## `branch_fold_cmp`

- hash: 394fece198
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Six flat generators in source/opt/flat/scalar/branch.c (run through run_gens, first generator that returns >0 wins per instruction): branch_fold_test_zero and branch_fold_cmp turn a constant TEST_ZERO / CMP followed by JUMPIF into JUMP or NOP; setif_branch_fuse turns CMP, SETIF, [copy], TEST_ZERO, JUMPIF into CMP, JUMPIF; setif_branch_remat redoes a CMP at every later branch on its SETIF result and deletes the SETIF; setif_xor_invert turns SETIF + `XOR #1/#0` into one inverted/plain SETIF; bool_call_norm turns `CALL _Bool f -> T; CMP T,#0; SETIF !=` into a copy.

**Needs.**
1. (fold_test_zero, fold_cmp) The JUMPIF found is reached only from the folded compare: no label on it or on a NOP between.
2. (fold_test_zero, fold_cmp) The JUMPIF is the only reader of the folded flags: a second JUMPIF, SETIF or SELECT after it would read stale flags once the compare is removed.
3. (fold_cmp) The constant verdict has the width and signedness of the compare (32 vs 64 bit, signed vs unsigned tokens).

**Checked by.**
1. NOTHING for fold_test_zero (73-98 never test jump_q->is_jump_target nor NOP labels); fold_cmp (146-150) the same.
2. NOTHING for fold_cmp (162-170 leave a later SETIF/JUMPIF untouched); fold_test_zero partly: 109-131 folds only the first SETIF after the JUMPIF, a second SETIF/JUMPIF is not looked at.
3. branch.c: ir_branch_eval_const_cmp lines 35-71 (u32/s32 casts for 32 bit, evaluate_compare_condition for 64 bit).

**Tried.**
- 1/2 (fold_test_zero, fold_cmp): m1.c (`j && (a*0)`, `j || ...`, `if (...)` shapes, 64-bit): wrong at -O1/-O2/-Os, but only through the known bug cmp-setif-fold-ignores-second-setif (cmp_expr_fold, const_prop_tmp); with those two passes disabled the judge says same. Not a new bug. m2.c, c1.c shapes with always_inline constants: same (the compare folded but no second flag reader exists at that stage).
- 3: k32.c and k64.c, all six relations, signed and unsigned, 7 and 8 boundary values each, constants through always_inline: same (the folds acted, checked by t1.c's dump).

**Open.**
- Flag readers after a folded compare (2): from C the only shape I found (CMP; SETIF; SETIF, 64-bit `&&`) is the known bug, fixed in other passes; the fold passes here have no check of their own.
- Individual generators cannot be switched off with TCC_DISABLE_PASS (run_gens does not look at the name); only the pipeline pass "setif_fuse" can, so "same" was shown with dumps (first setif_fuse block changed), not with A/B.
- Weak: the judge cannot count lines for OPT_GEN_FLAT, so "same" proves only that the output agreed; helpers only read (evaluate_compare_condition's body in another file, invert_cond_token only partly: 0x94-0x95, 0x9c-0x9f, 0x92-0x93 seen).
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/branch.c:branch_fold_cmp` and `TCC_DISABLE_PASS=gen:branch_fold_cmp` work, so the "same" verdicts above can be re-judged per generator.

## `setif_branch_fuse`

- hash: aaad979cf0
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Six flat generators in source/opt/flat/scalar/branch.c (run through run_gens, first generator that returns >0 wins per instruction): branch_fold_test_zero and branch_fold_cmp turn a constant TEST_ZERO / CMP followed by JUMPIF into JUMP or NOP; setif_branch_fuse turns CMP, SETIF, [copy], TEST_ZERO, JUMPIF into CMP, JUMPIF; setif_branch_remat redoes a CMP at every later branch on its SETIF result and deletes the SETIF; setif_xor_invert turns SETIF + `XOR #1/#0` into one inverted/plain SETIF; bool_call_norm turns `CALL _Bool f -> T; CMP T,#0; SETIF !=` into a copy.

**Needs.**
5. (fuse) Only NOPs between CMP, SETIF, [copy], TEST_ZERO/CMP #0, JUMPIF; none of the three/four instructions is a join point.
6. (fuse) The removed SETIF/copy values have no other reader (single use, alias dead or single-use); the JUMPIF still reads the flags of the CMP when the TEST is gone; the token is inverted correctly (integer tokens only).

**Checked by.**
5. branch.c:182-186, 242 (the three jump-target tests; the copy at 200 and the CMP/alias are checked at 200 only).
6. branch.c:252-298 (single-use and the dead-alias scan 266-287), 306-314 (token); flags themselves: only adjacency, 182-224.

**Tried.**
- 5/6: b1.c, r1.c .. r5.c, q1.c, q3.c, q4.c (the fuse acted in each by dump): same.

**Open.**
- Flag readers after a folded compare (2): from C the only shape I found (CMP; SETIF; SETIF, 64-bit `&&`) is the known bug, fixed in other passes; the fold passes here have no check of their own.
- Individual generators cannot be switched off with TCC_DISABLE_PASS (run_gens does not look at the name); only the pipeline pass "setif_fuse" can, so "same" was shown with dumps (first setif_fuse block changed), not with A/B.
- Weak: the judge cannot count lines for OPT_GEN_FLAT, so "same" proves only that the output agreed; helpers only read (evaluate_compare_condition's body in another file, invert_cond_token only partly: 0x94-0x95, 0x9c-0x9f, 0x92-0x93 seen).
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/branch.c:setif_branch_fuse` and `TCC_DISABLE_PASS=gen:setif_branch_fuse` work, so the "same" verdicts above can be re-judged per generator.

## `setif_branch_remat`

- hash: 4b7290123d
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Six flat generators in source/opt/flat/scalar/branch.c (run through run_gens, first generator that returns >0 wins per instruction): branch_fold_test_zero and branch_fold_cmp turn a constant TEST_ZERO / CMP followed by JUMPIF into JUMP or NOP; setif_branch_fuse turns CMP, SETIF, [copy], TEST_ZERO, JUMPIF into CMP, JUMPIF; setif_branch_remat redoes a CMP at every later branch on its SETIF result and deletes the SETIF; setif_xor_invert turns SETIF + `XOR #1/#0` into one inverted/plain SETIF; bool_call_norm turns `CALL _Bool f -> T; CMP T,#0; SETIF !=` into a copy.

**Needs.**
7. (remat) No label between CMP and SETIF; SETIF is the only definition of sv, sv is not volatile, 32-bit, TEMP or VAR; its address is not taken or written through.
8. (remat) Every read of sv is a TEST_ZERO / CMP #0 directly followed by a JUMPIF on EQ/NE with no label in between, after the SETIF in program order, at most 8, not annotated in the barrel-shift / half-word side tables; reads of sv in operand slots the scan does not walk do not exist.
9. (remat) Each register operand of the CMP holds the same value at every use as at the CMP: a TEMP with exactly one explicit definition (no implicit definition, no write through a pointer or post-increment), not a memory read; the compare may run at a later point and in later loop iterations.
10. (remat) The pool slots taken for the new CMPs exist before anything is changed.

**Checked by.**
7. branch.c:388-390 (label), 394-404 and 464-472 (def scan, redefinition returns 0), 402 (INT64), 404 (volatile); address-taken variables: the use scan 475-506 rejects any other mention.
8. branch.c:474-516 (reads limited to TEST_ZERO / CMP #0 + JUMPIF), 485 (u < si, count), 487 (annotations), 514 (labels), 518-527 (token); operand slots beyond dest/src1/src2/MLA accumulator (SELECT's fourth word, other 4-word ops) are NOT walked at 475-482 (NOTHING for those opcodes; SELECT reads flags, so not reached from C in my tries).
9. branch.c:417-428 (TEMP only, not lval/local/sym), 464-468 and 534 (reg_defs == 1). Loop-carried use across a path that skips the CMP: no line; the SSA stage that follows turns it into a phi (ssa:rename), so it held in every try.
10. branch.c:542-551.

**Tried.**
- 7: q4.c (address of the SETIF variable taken and written through pe), q2.c (setjmp/longjmp over e), q1.c (64-bit operands, shift-annotated compare): same.
- 8/9: r1.c, r4.c, r5.c (SETIF only on iteration 0 inside a loop, use on every iteration, call-heavy bodies for register pressure; the remat acted, the use label is not checked between SETIF and use): same at all levels. q3.c (several uses, switch, `&&`, `||`, `while (e2 && ...)`): same.

**Open.**
- The remat use scan walks only dest/src1/src2/MLA accumulator (475-482); an opcode that reads sv in another operand word would lose its definition. SELECT's condition word seemed to be flags, not a vreg: not confirmed from the code of if_convert.
- Flag readers after a folded compare (2): from C the only shape I found (CMP; SETIF; SETIF, 64-bit `&&`) is the known bug, fixed in other passes; the fold passes here have no check of their own.
- Individual generators cannot be switched off with TCC_DISABLE_PASS (run_gens does not look at the name); only the pipeline pass "setif_fuse" can, so "same" was shown with dumps (first setif_fuse block changed), not with A/B.
- Post-increment writeback (a temp compared by remat and also advanced by LOAD_POSTINC) was not tried; those ops appear after this pass in the pipeline as far as I read.
- Weak: the judge cannot count lines for OPT_GEN_FLAT, so "same" proves only that the output agreed; helpers only read (evaluate_compare_condition's body in another file, invert_cond_token only partly: 0x94-0x95, 0x9c-0x9f, 0x92-0x93 seen).
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/branch.c:setif_branch_remat` and `TCC_DISABLE_PASS=gen:setif_branch_remat` work, so the "same" verdicts above can be re-judged per generator.

## `setif_xor_invert`

- hash: dc203d2ea3
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Six flat generators in source/opt/flat/scalar/branch.c (run through run_gens, first generator that returns >0 wins per instruction): branch_fold_test_zero and branch_fold_cmp turn a constant TEST_ZERO / CMP followed by JUMPIF into JUMP or NOP; setif_branch_fuse turns CMP, SETIF, [copy], TEST_ZERO, JUMPIF into CMP, JUMPIF; setif_branch_remat redoes a CMP at every later branch on its SETIF result and deletes the SETIF; setif_xor_invert turns SETIF + `XOR #1/#0` into one inverted/plain SETIF; bool_call_norm turns `CALL _Bool f -> T; CMP T,#0; SETIF !=` into a copy.

**Needs.**
11. (xor_invert) The previous non-NOP is the SETIF that defines src1; src1 has one use; no label between SETIF and XOR; the token is invertible; the flags are those of the SETIF's CMP/FCMP and the inverted token is right for floats too.

**Checked by.**
11. branch.c:591-603 (previous non-NOP, SETIF, single use), 613-615 (labels), 619-624 (token); float flags: NOTHING in this file, relies on invert_cond_token and on the FCMP SETIF tokens.

**Tried.**
- 11: x1.c (double and float, all six relations, `^ 1`, `!`, `^ (k != 0)`, NaN operands): same; x2.c dump shows the xor fold fires on integers and on doubles.

**Open.**
- Flag readers after a folded compare (2): from C the only shape I found (CMP; SETIF; SETIF, 64-bit `&&`) is the known bug, fixed in other passes; the fold passes here have no check of their own.
- Individual generators cannot be switched off with TCC_DISABLE_PASS (run_gens does not look at the name); only the pipeline pass "setif_fuse" can, so "same" was shown with dumps (first setif_fuse block changed), not with A/B.
- Weak: the judge cannot count lines for OPT_GEN_FLAT, so "same" proves only that the output agreed; helpers only read (evaluate_compare_condition's body in another file, invert_cond_token only partly: 0x94-0x95, 0x9c-0x9f, 0x92-0x93 seen).
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/branch.c:setif_xor_invert` and `TCC_DISABLE_PASS=gen:setif_xor_invert` work, so the "same" verdicts above can be re-judged per generator.

## `bool_call_norm`

- hash: 7f4e768302
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Six flat generators in source/opt/flat/scalar/branch.c (run through run_gens, first generator that returns >0 wins per instruction): branch_fold_test_zero and branch_fold_cmp turn a constant TEST_ZERO / CMP followed by JUMPIF into JUMP or NOP; setif_branch_fuse turns CMP, SETIF, [copy], TEST_ZERO, JUMPIF into CMP, JUMPIF; setif_branch_remat redoes a CMP at every later branch on its SETIF result and deletes the SETIF; setif_xor_invert turns SETIF + `XOR #1/#0` into one inverted/plain SETIF; bool_call_norm turns `CALL _Bool f -> T; CMP T,#0; SETIF !=` into a copy.

**Needs.**
12. (bool_call_norm) The CMP is reached only from the call (no label on it or on a NOP between); the callee really returns 0/1 (AAPCS _Bool); the SETIF is not a join point.

**Checked by.**
12. branch.c:655-675 for the previous call, 686 (token); the CMP being a jump target and NOP labels: NOTHING; "callee returns 0/1": the declared type at 671-673, an assumption (comment above the pass), not a check.

**Tried.**
- 12: n1.c .. n4.c (ternary with a bool call on one arm, bool call alone): the CALL; CMP adjacency with a label on the CMP did not appear in the IR (a copy `T1 <- T0` always sits in between), so the missing label test was not reached from C; n3.c, n4.c judged same.

**Open.**
- Flag readers after a folded compare (2): from C the only shape I found (CMP; SETIF; SETIF, 64-bit `&&`) is the known bug, fixed in other passes; the fold passes here have no check of their own.
- bool_call_norm: no jump-target test on the CMP or between; unreachable in my programs because a phi copy always separates call and CMP at the point where this pass runs. A pass that coalesces the copy before ra:setif_fuse would make it reachable.
- Individual generators cannot be switched off with TCC_DISABLE_PASS (run_gens does not look at the name); only the pipeline pass "setif_fuse" can, so "same" was shown with dumps (first setif_fuse block changed), not with A/B.
- Weak: the judge cannot count lines for OPT_GEN_FLAT, so "same" proves only that the output agreed; helpers only read (evaluate_compare_condition's body in another file, invert_cond_token only partly: 0x94-0x95, 0x9c-0x9f, 0x92-0x93 seen).
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/branch.c:bool_call_norm` and `TCC_DISABLE_PASS=gen:bool_call_norm` work, so the "same" verdicts above can be re-judged per generator.

## `setif_paired_fuse`

- hash: 5878f4f296
- status: draft
- report: setif-paired-fuse-misses-switch-and-label-entries.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `CMP; t <- SETIF; TEST_ZERO t (or CMP t,#0); JUMPIF EQ/NE` to `CMP; JUMPIF cond` when every read of
VAR/TEMP t in the function is a zero test right after a definition of t.

**Needs.**
1. No jump lands after the SETIF up to and including the JUMPIF.
2. No switch table entry lands there.
3. No `&&label` (`goto *p`) lands there.
4. No `asm goto` edge lands there.
5. Every explicit read of t (src1, src2, MLA accumulator, write through t) is its own adjacent zero test.
6. t is not read by another route (address, nested function, volatile).
7. The test reads all of t that the SETIF wrote.
8. No later instruction reads the flags the removed zero test set (second JUMPIF/SETIF/SELECT on either edge).
9. The JUMPIF condition is EQ/NE and the SETIF condition is inverted correctly.
10. The new JUMPIF condition is right for the CMP's width (64-bit lowering).

**Checked by.**
1. 723, 730, 810-811, 819 (flag set by `ir/gen/jump.c`)
2. NOTHING at the first run (report; flag not yet derived)
3. NOTHING (report)
4. 723, 730 (`ir/gen/asm.c` marks targets)
5. 771-795, 816, 819
6. 822
7. 741 (INT64 rejected)
8. NOTHING
9. 829-836
10. NOTHING in this function (relies on codegen)

**Tried.**
- 8: switch on t, `t != 0`, ternary, loop on t (`out/flags.c`): same, but lines 819-840 did not run, so not attacked.
- 10: `long long` signed/unsigned compares into `int t` (`out/w64.c`): same, rewrite ran.
- 4: `out/asmgoto.c`: same, rewrite refused.
- 5: asm input and `+r` of t (`out/asmread.c`): same, rewrite refused.
- 6: nested function reading t (`out/nested.c`): same, stopped at line 823.
- Entries the pass does not see: `out/sw.c` (switch case fall-through into the test) hit at -O1/-O2/-Os, `out/g_sc.c`
  and `out/g_sh.c` (`goto *p` to the test, signed char / short t) hit at -O1/-O2/-Os:
  setif-paired-fuse-misses-switch-and-label-entries.md.
- `out/goto.c` (int t) and `out/g_u.c` (unsigned t), the same `goto *p` shape: o0, the -O0 code reads t at the label
  without reloading it (`cmp r0,#0` with r0 the jump address): docs/bugs/codegen-drops-reload-at-address-taken-label.md.

**Open.**  Condition 8 never reached by a program. setjmp re-entry not tested (`out/setjmp.c` was invalid).
`setif_window_fuse`, the `setif_branch_fuse` generator and the second run (`ra:setif_fuse`) not examined for the same
missing entries.

## `ir_branch_cmp_width`

- hash: e307ab8f73
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 64 if either operand has btype INT64, else 32 (trivial).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  no program (trivial)

**Open.**  nothing

## `ir_branch_eval_const_cmp`

- hash: d70716679d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Evaluates a constant compare under a token: 32-bit truncating signed/unsigned when neither operand is INT64, else 64-bit via evaluate_compare_condition; -1 for an unknown token.

**Needs.**  1. the compare width is the width the CMP is executed at
2. signed vs unsigned token picks the right interpretation of the truncated values
3. an unknown token returns -1 (caller declines)

**Checked by.**  1. line 38 via ir_branch_cmp_width (btype of both operands); the caller's operands are immediates, so btype is the only width evidence
2. lines 46-65 (u1/u2 vs s1/s2)
3. line 66-70 falls to evaluate_compare_condition default -1; caller line 159

**Tried.**  c2.c, c3.c (judged same): 64-bit consts via locals (== > < unsigned/signed, high-half-only differences), 32-bit all conds, narrow char/short mixed with int, 64-bit vs int constants, pointers, _Bool. 20 of 30 lines ran in c3; unrun lines are the LE/GT/ULE/UGT arms (their sibling arms are identical in form).

**Open.**  Lines 64-67 (ULE/UGT in 32-bit) never reached by a program; they read correct by inspection. A 64-bit compare whose two immediates both carry INT32 btype would take the 32-bit path; none found.

## `remat_annotated`

- hash: ff4f8aadef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the CMP's orig_index carries a barrel-shift, 64-bit dead-half, zero-half or BFI annotation (a rematerialised compare would lose it).

**Needs.**  1. every side table that changes what a CMP compares is listed

**Checked by.**  1. the four lookups at 340-341; completeness of the list is not checked here (NOTHING proves no fifth side table exists)

**Tried.**  w2/w4/s1 ran it (annotation absent); no annotated CMP program tried.

**Open.**  Whether another annotation table (e.g. cmp_field_fuse results) exists; not looked at. Gate is in the caller (line 385).

## `paired_index`

- hash: 6e25304f16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps a VAR or TEMP vreg to one index in a combined array, or -1 (PARAM, negative, out of range).

**Needs.**  1. result < next_local_variable + next_temporary_variable
2. PARAM and other types give -1

**Checked by.**  1. lines 713 and 715 bound by the counts; 716 for other types
2. line 716

**Tried.**  run by all programs; arrays sized nv+nt+1 by every caller.

**Open.**  nothing

## `paired_prev`

- hash: 7dfc077401
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of the previous non-NOP instruction, or -1 when none or a jump lands on i or on a NOP between them.

**Needs.**  1. no entry between the previous instruction and i
2. no entry at i

**Checked by.**  1. lines 730-731 (NOP with is_jump_target)
2. line 723
A switch-table or `&&label` entry not recorded in is_jump_target is not seen (open report setif-paired-fuse-misses-switch-and-label-entries.md).

**Tried.**  w4/s1 judged same; the open report is the known gap.

**Open.**  Whether is_jump_target covers switch tables and label addresses (report says no).

## `paired_zero_test`

- hash: 6fd5e8f556
- status: draft
- report: setif-paired-fuse-misses-switch-and-label-entries.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when operand k=1 of u is a zero test (TEST_ZERO or CMP #0) of vr, on a non-64-bit plain value, right after an instruction that defines vr.

**Needs.**  1. the read is a pure value read of vr (no lval, defines flag)
2. the previous instruction defines vr and no jump lands between
3. 32-bit or narrower only

**Checked by.**  1. line 741 (vreg, dest_defines, not INT64)
2. 751-755 via paired_prev (jump targets only)
3. line 741

**Tried.**  p1.c (bool also read by a MLA accumulator: counted as unpaired through k==3, same). SMLABB/UMAAL as a 4th reader are created only after setif_fuse (regalloc_entry.c:3423+), so the k==3 MLA-only test is enough today.

**Open.**  Entries that is_jump_target does not record (known report).

## `setif_window_op_ok`

- hash: 86903cd88c
- status: draft
- report: setif-window-fuse-eq64-sbcs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether an instruction may sit between SETIF and its zero test: not a jump target, not BLOCK_COPY/SWITCH_LOAD, no 64-bit ADD/SUB, no flag/branch/call/asm/... hazard.

**Needs.**  1. the window instruction does not change flags in the final code
2. no entry into the window
3. the 64-bit EQ/NE consumer is still found by the backend

**Checked by.**  1. hazard bits at 875-881, 64-bit ADD/SUB at 868-874; the rest by the backend's flags_safe()
2. line 857 only (a jump to a NOP is the open join-nop-target report)
3. NOTHING (open report setif-window-fuse-eq64-sbcs.md)

**Tried.**  w4.c: 64-bit shifts, mul, neg, or, 32-bit div/rem/abs/min/ctz/mul/not as window STORE values, judged same. w5.c: soft-float/64-bit div ops in the window; the walk never completed (setif_window_count did not run), so the window does not form with those ops.

**Open.**  Ops that lower to helper calls inside a window were not shown to form a window at all.

## `setif_window_count`

- hash: d7fdb6d277
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Counts per VAR/TEMP: source mentions (src1, src2, slot3), plain definitions, and non-plain destination writes.

**Needs.**  1. every read of a vreg is counted (src1, src2, slot-3 operands)
2. a write-through dest is counted as bad_defs
3. array sizes cover every index
4. counters do not wrap

**Checked by.**  1. lines 932-946 (accum of MLA/slot3 ops counted at 941)
2. lines 926-929
3. nv = locals+temps+1 matches paired_index
4. NOTHING for >65535 defs of one vreg (uint16_t plain_defs/bad_defs)

**Tried.**  s1.c judged same (27 of 29 lines). Wrap at 65536 defs not tried: it needs a 65536-instruction function.

**Open.**  Wrap of uint16_t counters on a huge generated function.

## `setif_window_count_free`

- hash: d6902e77da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the three count arrays (trivial).

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  no program

**Open.**  nothing

## `setif_window_condition`

- hash: d3496c7396
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Condition token a SETIF, or a SELECT of #1/#0 (or #0/#1, inverted), would put in a flag; -1 otherwise.

**Needs.**  1. a SELECT is accepted only for plain 1/0 or 0/1 immediates
2. invert_cond_token is right for the token
3. the SELECT's flags come from the CMP the caller found

**Checked by.**  1. lines 964-971
2. invert_cond_token (cond_util.c), run by s1.c with all 10 integer tokens
3. caller setif_window_fuse line 983-995 (CMP then NOP*, no jump target)

**Tried.**  s1.c: eq/ne/lt/ge/le/gt and unsigned, plain, negated and ?: forms, judged same.

**Open.**  FP tokens after FCMP never reach (start is a CMP).

## `tcc_ir_opt_setif_branch_fuse`

- hash: 98d304887a
- status: draft
- report: setif-window-fuse-eq64-sbcs.md, setif-window-fuse-join-nop-target.md, setif-paired-fuse-misses-switch-and-label-entries.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pass entry: runs zero-return, the gens, setif_paired_fuse and setif_window_fuse; returns the change count.

**Needs.**  1. skip functions with fewer than 4 instructions
2. the sub-passes are individually sound
3. ctx is freed before the non-ctx passes (they rebuild nothing from it)

**Checked by.**  1. line 1198
2. NOTHING at the pass level: known gaps are the three open reports
3. line 1204 before 1205

**Tried.**  w4, s1, p1, c2, c3 judged same.

**Open.**  Soundness of the sub-passes beyond the three open reports.
