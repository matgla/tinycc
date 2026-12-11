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
