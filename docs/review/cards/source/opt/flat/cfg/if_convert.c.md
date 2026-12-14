# source/opt/flat/cfg/if_convert.c

## `tcc_ir_opt_setif_neg_to_select`

- hash: 413f834cca
- status: draft
- report: setif-neg-join-target.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites `t <- SETIF cond; r <- #0 SUB t` (t used once, CMP/TEST_ZERO right before) as `r <- SELECT(#-1,#0,cond)` and NOPs the SETIF.

**Needs.**
1. `0 - (cond?1:0)` equals `cond?-1:0` (value identity).
2. The SETIF's only use is the SUB (NOPing it is safe) and t has no other definition reaching the SUB.
3. The flags at the SELECT are those the SETIF read: nothing clobbers them between CMP and SUB, and no other path enters between (no jump target at the SUB or between).
4. The SELECT result type matches the SUB dest (width, signedness; 64-bit, narrow).
5. SUB is a plain subtraction (src1 literal 0, not a symbol) and src2 is exactly t.
6. cond comes from a literal SETIF src1.

**Checked by.**
1. line 43 comment, algebra holds; checked
2. line 92 only counts uses: NOTHING for "no other definition"
3. lines 79, 97-104 cover straight-line adjacency; NOTHING for jump targets
4. lines 111-113 (btype lowerable)
5. lines 83-88
6. line 106

**Tried.**  Cases 4 and 1: a1.c (int, long long, signed char, unsigned short, float, double compare): same. Case 2/3: hit, see report.

**Open.**  Whether other passes before ZZ2 can make a SETIF/SUB pair that has a jump target between them in single-def form (not looked at); 64-bit dest is rejected only if irop_btype_select_lowerable says so, its table not read.

## `tcc_ir_opt_select`

- hash: f47a46583b
- status: draft
- report: select-call-diamond-reads-both-arms.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns JUMPIF diamonds (call with one constant argument in both arms, two ASSIGN/LOAD arms, a pure-compute arm with a merge assign, SETIF+0, two constant RETURNVALUEs) into one SELECT, NOPs the arms and the jumps, and first turns `JUMPIF C->A; JUMP->B; A:` into `JUMPIF !C->B`.

**Needs.**
1. The flags that the SELECT reads are those of the CMP before the JUMPIF; nothing between changes them (the hoisted compute is flags-safe).
2. Nothing but this JUMPIF enters the else arm, the then arm or the instructions between (jump, switch case, label whose address is taken, asm goto label), NOP positions included.
3. Each arm is exactly the shape matched (one instruction + JUMP; nothing else is NOPed).
4. A value evaluated on both paths cannot fault and has no side effect (no lvalue / volatile / float variable); its operands are available before the diamond.
5. Same destination vreg in both arms; types the SELECT handles (32 bit or narrower, no float, no 64 bit); narrow values keep their extension.
6. Call diamond: same callee, one argument, merge is the instruction after the else call.
7. Normalisation: the JUMP is unconditional, has no other predecessor, A is the next real instruction, `!C` is the exact negation.
8. Computed arm: the compute is pure, non-faulting, 32 bit or narrower, single use; the else arm writes the merge variable.
9. The jump counts jt_cnt stay right after each rewrite.

**Checked by.**
1. 595-607 (safe-compute list, i32 only); the flags-safe emission is in the code generator, not read. Other patterns: nothing lies between CMP and JUMPIF.
2. 337-352 for jumps, 252-269 for switch tables; NOTHING for labels whose address is taken and asm goto labels (known: select-ignores-label-address.md); NOTHING for a jump to a NOP between else_target and the else instruction (jt_cnt counts exact positions).
3. 516-545, 605-631, 693-719, 776-778.
4. ASSIGN/LOAD diamond 509, 530; computed arm 595-599, 628 (ir_ifconv_arm_value_safe); call diamond NOTHING (435-445 test the tag only): select-call-diamond-reads-both-arms.md; return diamond NOTHING (tag only), but the frontend gives a separate LOAD.
5. 443, 547-550, 620, 629.
6. 404-407, 412, 418, 422-429.
7. 303-305, 327 (ir_negate_condition).
8. 595-631.
9. 245-248, JT_NOP_JUMP, 309-310, 463, 560, 791.

**Tried.**
- 2, labels whose address is taken and asm goto: known bug select-ignores-label-address.md; not rerun.
- 2, jump to a NOP in the else arm: a5.c and e2.c, a dead statement before a label in the else arm; the NOP is compacted away before the pass (IR before ZZ2_sel has none), the case did not form.
- 4 return diamond: `return *(volatile int*)A` keeps a separate LOAD (d10); two globals too (d11).
- 1: ADD SUB MUL AND OR XOR SHL SAR SHR as the compute arm, signed, unsigned, char, short, 64-bit, division, global operands (c1.c, a2.c): same.
- 5: constants that need movw/movt, symbols, narrow returns, bool, float and double returns, NaN compares (a4.c, b1.c, a6.c): same.
- 6: calls through a function pointer in a struct, array or parameter (b2.c): not converted (src1 is no Sym), no wrong code.
- 7: `if (sel) goto L` shapes (a5.c, e2.c): same.

**Open.**
- Weak: the SETIF diamond (679-735) never ran: a then arm that starts with SETIF right after the JUMPIF did not appear in about 20 shapes (e1.c); not tested.
- The verdict of the program of the report is "o0", not "hit": the pass runs at -O0 as well. The cause was checked in the assembly (unconditional ldr) and with TCC_DISABLE_PASS=select (tcc -O0 then agrees with the hosts).
- A jump to a NOP position (condition 2) could not be built from C.
- The code generator's flags-safe emission of the compute ops and the SELECT lowering (IT block limits with 32-bit constants) were checked through output only, not read.
- Whole function read; no line range skipped.

## `ir_ifconv_arm_value_safe`

- hash: e9739bbc67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if the LOAD's source is an immediate, or a non-lvalue non-float value; 0 for an lvalue source or a float arm.

**Needs.**
1. An arm read that is hoisted before the branch cannot fault or be volatile (lvalue sources refused).
2. A float arm is refused (soft-float compare condition).
3. The arm's own operand type is what is tested: src1 only, so the caller must also test the dest/else types.

**Checked by.**
1. if_convert.c:147 (`irop_op_is_lval` returns 0).
2. if_convert.c:150.
3. if_convert.c: tcc_ir_opt_select, lines 547-549 (`irop_btype_select_lowerable` on dest, then and else values) in the ASSIGN diamond, line 629 (else value) in the compute diamond.

**Tried.**  a5.c (`x > c ? x : 5`, `c ? x : y`): same, 7 of 8 lines (148, the lvalue refusal, not). Nothing missing here. The known select-call-diamond-reads-both-arms report is about the call-diamond callers, not this function.

**Open.**  An immediate that is a symbol address is accepted (safe, no read).

## `ir_ifconv_is_safe_compute`

- hash: 3d62a6a25f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 for ADD SUB MUL AND OR XOR SHL SAR SHR (no division, no carry/flag forms, no memory ops); 0 otherwise.

**Needs.**
1. The op itself cannot trap (division excluded).
2. The operands of the op cannot fault or be volatile: an lvalue (DEREF) operand of a hoisted compute is a memory read.
3. The op is 32-bit or narrower (caller).

**Checked by.**
1. The switch, lines 164-173.
2. NOTHING in this function. The caller if_convert.c: tcc_ir_opt_select (595-636) tests only the SELECT-side `masg_src` for lval, not the operands of then_q1.
3. if_convert.c:603 (`tc_is_i32`).

**Tried.**  Looked for a program where a then-arm compute reads through a pointer on the not-taken path. Four programs (out/a1-a4.c). Every pointer dereference in a then arm is preceded by `T0 <-- P` ASSIGN copy of the pointer, so then_q1 is an ASSIGN and the compute pattern is never reached (judge: missed or same, no difference). A global operand (`x + gx`) reaches the check, but a global read cannot fault; a volatile global read would be speculated, but its effect is not visible to the hosts. No hit.

**Open.**  Whether any frontend shape puts a deref operand in the first then-instruction with a faulting pointer; a volatile global arm is hoisted (not observable by the judge).

## `tcc_ir_ifconv_match_predicated_select`

- hash: d668ab9934
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a 32-bit `0 - x` SUB directly followed (past NOPs) by a SELECT that takes its single-use result as then-arm and whose dest and else are the same register, returns the SELECT index and condition.

**Needs.**
1. The SUB is a negate (src1 imm 0), non-64-bit, with a dest vreg.
2. The next real instruction is a SELECT whose src1 is the SUB result and that result has no other use.
3. The SELECT dest and else operand are the same physical register, not spilled or dereferenced, so the else path is a no-op.
4. The flags still hold the SELECT's condition (caller: codegen.c 5534 `codegen_flags_live`).

**Checked by.**
1. Lines 185-193.
2. Lines 195-203.
3. Lines 208-214.
4. source/ir/codegen.c:5534 (caller).

**Tried.**  Nothing missing found by reading; a1-a4 did not reach it; a5.c (`if (c > 3) x = -x;` and similar negate arms): same, 21 of 28 lines.

**Open.**  Whether the SUB's own sources could be the register that the SELECT dest/else shares (left to tcc_gen_machine_can_predicate_alu in the caller).

## `tcc_ir_opt_post_ra_forward_diamond`

- hash: 7c20eaf23f
- status: draft
- report: post-ra-forward-diamond-drops-live-pointer-copy.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: rewrites

**Says.**  Turns `JUMPIF c -> T; coalesced copies; JUMP M; T:` into `JUMPIF !c -> M`, NOPs the copies and the JUMP, redirects
jumps and switch entries that landed there, and sets phi_pinned on the copies' vregs; returns the number of rewrites.

**Needs.**
1. T and M are real instruction indices, M forward of the JUMP.
2. The region is only ASSIGNs and one JUMP, and T is the instruction after it.
3. Each ASSIGN's dest and src are in the same register(s) at that point, neither spilled.
4. Those registers are in the same register file (core or VFP).
5. Each ASSIGN is a pure copy: no memory read or write, no width or int/float conversion.
6. No later step moves one side of a removed copy without the other.
7. The inverted condition is the exact negation, unordered floats included.
8. Every JUMP, JUMPIF and switch entry into the region is redirected to M.
9. No other way into the region exists (label address, `asm goto`).

**Checked by.**
1. 847, 863, 870.
2. 854-875 (a NOP in the region stops the match).
3. 888-914, doubtful: takes the last ls.intervals entry per vreg, not the one covering the index (open report).
4. NOTHING (LSLiveInterval.reg_type is not compared).
5. NOTHING explicit: 874-914 look at vreg and register only, not is_lval or btype; 914 rejects a 32/64-bit mix through r1.
6. 933-934, honoured at regalloc.c:673 and 711 and codegen.c:1952, 2349, 3707. The return and argument peepholes in
   codegen.c do not test it; from reading, their `li->start == i` test keeps them off these vregs.
7. 937 (`invert_condition`; ARM condition pairs are complements).
8. 963-976, 978-985.
9. NOTHING: a real gap, masked in a default build by other passes with the same gap (Open).

**Tried.**
- 4: out/fl.c, hard-float union float-to-unsigned in one arm: same (not confirmed that a VFP/core pair reached the test).
- 5: out/a.c, out/b.c, deref, self-pointer store and narrowing casts: missed, these become LOAD/STORE or never form the region.
- 6: out/p.c, out/q.c, out/fl.c, phi copies over calls, 64-bit, loops, high register pressure: same.
- 7: out/q.c f4 with a NaN operand: same.
- 9: wrong by default at -O1, -O2, -Os, each time through another pass first. `TCC_DISABLE_PASS` at -O1:
  out/l1.c, l3.c, l4.c right with `select` off (`select-ignores-label-address.md`); out/u1.c right with `jt:invert` off
  (`jumpif-invert-ignores-label-address.md`); out/c.c, d.c, as.c, l5.c (also wrong at -O0: `select`), s1.c, s2.c, t1.c,
  t2.c, u2.c are right only with several passes off, see Open. No single pass off repairs them.
- 9: 123 generated shapes (verification; copies of int, 64-bit, float and pointer values in the arm, over calls and in
  loops, entered by `goto *` or `asm goto`), -O1 and -O2: the code of a default build is the same with and without this
  pass, so none shows the gap by default.

**Open.**
- Condition 9 is not checked and the gap is real, but no program was found where it changes a default build, so there is no
  report. With `TCC_DISABLE_PASS=select,ssa:cfg_cleanup,jt:invert`, out/l5.c (`goto *p`) and out/as.c (`asm goto`) print
  `110 130 130 23` instead of `110 130 110 13` at -O1, -O2 and -Os, and are right when `ra:fwd_diamond` is off too (out/c.c,
  d.c the same at -O1). The redirect loops (963-985) know JUMP, JUMPIF and switch entries only, then 988-990 NOP the JUMP
  that the label is on, and control falls into the then-body. Whoever fixes `select-ignores-label-address.md` and
  `jumpif-invert-ignores-label-address.md` must fix this pass as well (skip the diamond when a taken label or an `asm goto`
  target lies in [i+1 .. jump_idx]); l5.c and as.c then become its regression tests.
- `tcc_ir_opt_jumpif_invert` has a second caller with the same gap, `ssa:cfg_cleanup` (regalloc_entry.c:736): l5.c with
  `select,jt:invert,ra:fwd_diamond` off is wrong, with `ssa:cfg_cleanup` off too it is right. The jumpif-invert report names
  only the post-RA call.
- No program ran the redirect bodies (972-975, 981, 984): condition 8 is by reading only. Not run either: the early exits at
  860 (more than 8 copies), 864, 871, 879, 904 (a copy without a vreg is at 882; 904 is a spilled source) and 939. out/w.c,
  meant for the switch case, did not get the rewrite.
