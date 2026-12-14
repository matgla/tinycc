# source/opt/flat/scalar/cmp_expr_fold.c

## `tcc_ir_opt_cmp_expr_fold`

- hash: e9dd131046
- status: draft
- report: global-reload-add-fold.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces a CMP whose two operands are provably equal and its single flag consumer (JUMPIF/SELECT/SETIF) by the constant outcome of comparing equal values (plus a pre-step that turns `(x^y) cmp y` into `x cmp 0`).

**Needs.**
1. The operands are equal values at the CMP, not only equal expressions: no write to memory (global, pointer target) between two reads of the same location.
2. Floats are excluded (NaN).
3. Width and signedness of both operands match (a narrow view differs from a wide one).
4. A vreg named twice or by two defs means one value: single def, def reaches the CMP, not address-taken.
5. Volatile operands and instructions are left alone.
6. In the ADD/SUB fallback, the two bases have the same value at their defs: same base vreg not redefined, or two copies of one source that still holds one value.
7. CMP's flags have exactly one consumer (the next instruction), and that consumer is not a join target, since the CMP becomes a NOP.
8. Immediates compare equal as full 64-bit values of non-float, non-symbol operands.
9. Pure-def equality (ir_opt_pure_def_equal) of two single-def vregs covers the operands' values at both defs.

**Checked by.**
1. Lines 291 (ir_opt_nonvreg_expr_equal, same instruction), 339 and 395 (pure_def_equal); the ADD/SUB fallback lines 450-451 and 444-449 do NOT check memory: NOTHING for the base-load case (report global-reload-add-fold.md).
2. Lines 293-296, 304-313 (global lval); vreg-vreg folds (368-375, 395) have no float test, but float CMP was never folded in tries.
3. Lines 371-375 for x OP x only; the other branches do not compare btype; narrowing is explicit shifts in the IR, so no hit seen.
4. Lines 325-328 (mixed), 385-395 (addrtaken, def1 != def2, single def), 424-448 via cef_single_def_reaches (234-246).
5. Lines 273-282.
6. 423-425 and 444-449 for vregs; 450-451 for non-vreg sources: NOTHING (same bug as 1).
7. Main loop 481-534: NOTHING (the main loop does not call cef_flag_consumer; only cef_xor_cancel does, line 98 of helper).
8. Lines 293-297, 346-349.
9. ir_opt_pure_def_equal not read here.

**Tried.**
- 3: short/signed char/unsigned truncating copies of a+1 against int a+1: truncation is explicit SHL/SAR in IR, never folded (p1.c, same/missed).
- 7: CMP followed by two consumers (if/else-if, a>b / a<b, ternary of compares, switch of (a>b)-(a<b)): t1.c, same; the two-consumer shape did not appear from C.
- 2: float/double NaN with x==y, x<y on equal pure defs (p4.c missed, t2.c same).
- 4: loop shapes with single-def vregs (s3.c, same).
- Mixed vreg/global case (323-349), union views of one global with different width/signedness (p3.c): missed, IR shape did not occur.
- 1 through a pointer parameter (`*p` loads, store or call between): the loads go through different temps, so the line-444 same-source branch was not reached (q1.c, q2.c, same).

**Open.**  Lines 336-349 (mixed vreg vs nonvreg with ASSIGN def), 444-449 (same source vreg), 462-466 never ran. cef_xor_cancel not attacked. Condition 7 (is_jump_target on `next`, double consumer) not shown either way. ir_opt_pure_def_equal and the SELECT path (503-519) not exercised.
- 2026-12-04 (Claude Opus 5.5): body changed (820002bbab -> e9dd131046) by a9676d25a3: the flag reader comes from the shared `ir_opt_flag_consumer`, which refuses when a second consecutive SETIF/SELECT/JUMPIF reads the same flags (cmp-setif-fold-ignores-second-setif, closed).

## `cef_xor_cancel`

- hash: ca80da75c3
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  Rewrites `CMP (x^y), y` (either operand order, `==` or `!=`) into `CMP x, 0`, keeping the XOR instruction in place so its cancelled operand's load dies later.

**Needs.**
1. Only Z is read from the CMP's flags: the rewrite keeps Z and changes N, C and V.
2. No second instruction reads those flags.
3. The CMP operand that is replaced is the result of one XOR, defined exactly once in the function and before the CMP.
4. The XOR result, both XOR operands and the CMP's other operand are all 32-bit, so `x == 0` asks about the same bits as `(x^y) == y`.
5. The CMP's other operand denotes the same value as one of the XOR's operands.
6. The kept XOR operand denotes the same value at the CMP as at the XOR.
7. The kept operand's address vreg is not advanced between the XOR and the CMP.
8. No volatile access is lost or duplicated: neither CMP operand nor either XOR operand is a volatile read.
9. The CMP is not reached a second time (a jump target, a setjmp return) with a changed kept operand.
10. The kept operand is not redefined by the XOR instruction itself.
11. Nothing else in the function depends on the CMP's old operands.

**Checked by.**
1. 158-162.
2. `cef_flag_consumer` 84-109: the consumer must not be a jump target (93-94) and the next non-NOP must not be another SELECT/SETIF/JUMPIF (99-107).  Doubtful: it names three of the five flag readers (`ADC_USE` and `SUBC_USE` also read flags, `ir/op_props.c:24,27`) and looks at one instruction only.
3. 177-188.
4. 178 and 195-197.
5. 204-209 (`ir_opt_pure_expr_equal`, `opt/util/expr_equal.c`).
6. 214 -> `cef_memory_stable_between` 113-135: a memory write, call, branch or join in `(xor_def, i)` stops it (119-127) and so does a redefinition of the kept vreg (128-133).  Doubtful: 122-123 exempts `IR_HZ_JOIN_END`, `IR_HZ_VOLATILE`, `IR_HZ_NONLOCAL`, `IR_HZ_RETURN`, `IR_HZ_TRAP`, `IR_HZ_CHAIN` and 124-126 exempts the opcode hazards of `SWITCH_TABLE`, `ASM_INPUT`, `ASM_OUTPUT`, `VLA_SP_SAVE`, `VLA_SP_RESTORE`, `CALLARG_STACK`, `INIT_CHAIN_SLOT`.
7. NOTHING: `IR_HZ_UPDATES_SRC` is exempted at 121 and the scan at 128-133 looks only at destination vregs, so a `LOAD_POSTINC` that advances the kept address vreg is not seen.
8. 167-168 and 198-199, but `cef_operand_is_volatile_local` asks only whether a *vreg's* live interval is volatile; a volatile global named by a symbol operand is NOTHING.
9. NOTHING: `IR_HZ_JOIN_END` and `IR_HZ_NONLOCAL` are exempted at 122-123.
10. NOTHING: the scan at 128 starts at `from + 1`; unreachable, because 180 makes `keep == xor_vr` mean a read before the only definition.
11. NOTHING: implicit in `tcc_ir_set_src1` / `tcc_ir_set_src2_imm32` (217-218).

**Tried.**
1. 24 programs through DIR/judge: 23 `same`, 1 `rejected` (`out/g1_alias_loop.c`: clang refuses a definition that is also an alias).  The fold itself (217-221) ran in 15 of them; the best coverage was 45 of 54 lines (`out/e1_loop_param.c`, `out/e2_nested_xor.c`, `out/e3_two_cmps.c`, `out/f4_narrow.c`).
2. For 6: `out/f2_store_between.c` (a store to another object between the XOR and the CMP) is stopped at 214; `out/d1_vla_frame.c` and `out/d4_vla_param.c` let a `VLA_SP_RESTORE` through with a frame-slot kept operand and still print what the hosts print.
3. For 7: `out/d3_loop_ptr.c`, `out/e1_loop_param.c` and `out/g3_param_addr_loop.c` advance the pointer or the parameter after the CMP; `out/p2_shapes.c` shows `(*p ^ y) == (*p++, y)` puts a store to the pointer's vreg between the two, which 128-133 catches.  The unsequenced form the hosts accept does not exist.
4. For 8: `out/d2_vol_global_matched.c`, `out/f3_volatile_local.c` - `same`; the lost read of a volatile global is not observable in a single-threaded program.
5. For 9: `out/p5_loops.c` - the fold never fires on a jump-target CMP (the instrumented log prints `cmpJT=0` for every fold), because a label can only precede a statement and the XOR is always that statement's first instruction.  `out/p4_gaps.c` shows `__builtin_setjmp` between the XOR and the CMP does let the fold through (`FOLD ... between: SETJMP`), but the answer then depends on the order of the two operands of `==` (gcc takes the right one first, tcc the left), so the hosts and tcc -O0 cannot agree.
6. For 10: not reachable.
7. For 11: `out/f1_nomatch.c`, `out/e2_nested_xor.c` and `out/e3_two_cmps.c` (no match, nested XORs, two compares in one expression).

**Open.**
- The four `IR_LEGACY_GAP` exemptions at 121-126 need a decision, not a test; none is reachable from a program the hosts accept.
- A volatile global as the cancelled operand loses one mandated read; a memory-mapped target was not tried.
- Lines 262-460 of `cmp_expr_fold.c` (the rest of `tcc_ir_opt_cmp_expr_fold`) were not reviewed.
- The caller returns early for a function of more than 4000 instructions (line 253); not a wrong-code path.
- For the next reviewer: the fold never fires when the XOR result is a named local - a VAR operand is an lvalue and stops at 178, so `out/a1_loop_param.c` .. `out/a4_loop_ptr.c` only reached line 180.  The XOR result must be an unnamed temporary.
- 2026-12-04 (Claude Opus 5.5): body changed (a0ddf09118 -> ca80da75c3) by a9676d25a3: the flag reader comes from the shared `ir_opt_flag_consumer` (second-reader check); conditions above otherwise unaffected.

## `ir_opt_vreg_use_count`

- hash: e56822b813
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts non-NOP instructions that read the vreg as src1, src2 or MLA accumulator; -1 for bad input.

**Needs.**
1. Every operand slot that reads a vreg is scanned (src1, src2, MLA accum).
2. NOP'd instructions hold no live use.
3. The count is only trusted as "== 0" by the caller.

**Checked by.**
1. L31-33; LOAD_INDEXED/STORE_INDEXED scale slot and SELECT condition slot are immediates; a dest-position pointer use (STORE) is not scanned: NOTHING, but a SETIF result (0/1) used as a store address is not reachable from C.
2. L29.
3. cmp_expr_fold.c: ir_opt_setif_chain_cleanup L47.

**Tried.**  p1.c, p2.c (SETIF results used as array index and in stores, shared flags): same, no miscompile.

**Open.**  Dest-position uses (STORE address vreg) not counted; not reachable for a boolean temp.

## `ir_opt_setif_chain_cleanup`

- hash: a56c83071f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  After a fold, NOPs the two SETIFs feeding a compare and the CMPs directly before them when the SETIF results are otherwise unused.

**Needs.**
1. Both defs are SETIFs whose results have no remaining use (L45, L47).
2. The CMP before each SETIF sets flags read by nothing else.
3. The preceding CMP is not a jump target (L60, L63).
4. The scan backwards over NOPs finds the CMP that really feeds the SETIF.

**Checked by.**
1. L45, L47.
2. NOTHING: only the target check on the CMP; a second flag reader after the SETIF (shared CMP) is not examined.
3. L60, L63.
4. L50-55 (nearest non-NOP).

**Tried.**  p1.c: `t1=a<b; u=a>=b; t2=a<b` and variants with shared flags: same (the front end emits a CMP per comparison, no sharing observed; lines 52/55 NOP-skipping not reached).

**Open.**  Whether an earlier pass can make one CMP feed several SETIFs; then 2 would be violated. Not shown reachable.

## `cef_operand_is_volatile_local`

- hash: 802d3921fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the operand's vreg has a volatile live interval.

**Needs.**  none beyond the types (a "no" answer is acceptable only for non-volatile; false means folding proceeds).

**Checked by.**  L70-73 guard validity.

**Tried.**  p1-p5 ran it: same.

**Open.**  A volatile in memory (global) is guarded elsewhere (tcc_ir_instr_access_is_volatile).

## `cef_symref_same`

- hash: 80c4ba0b65
- status: draft
- report: cse-eq-deref-ignores-access-width-sign.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when both operands are symrefs to the same symbol and addend.

**Needs.**
1. Same symbol and addend (L80).
2. For lvalue use, same access type: NOTHING here (known report).

**Checked by.**
1. L80.
2. NOTHING.

**Tried.**  out/p6.c (added by the verifier: `g == g`, `&g == &g`, `g == h`, `&arr[1] == &arr[1]`, `s == s` on a short global) ran all 4 lines: same. Alias symbols are different syms, so a "no" is safe.

**Open.**  Width/sign of lvalue accesses is the open report.

## `cef_memory_stable_between`

- hash: 60b863a80f
- status: draft
- report: cse-eq-memory-stable-ignores-builtin-setjmp.md, cse-eq-memory-stable-ignores-join-at-second-read.md, global-reload-add-fold.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when no memory write, call or redefinition of the moved operand's vreg lies strictly between two indexes.

**Needs.**
1. No store, call, asm between from and to.
2. No join or returns-twice instruction in the range or at `to`.
3. Moved address vreg not redefined between.
4. to < from means no check.

**Checked by.**
1. L91-99 hazard mask.
2. NOTHING (join and setjmp: open reports).
3. L100-105.
4. L88 returns 1 (documented legacy gap; callers pass xor_def < i).

**Tried.**  p5.c reached it with a store between XOR and CMP (aliasing *r with *p): same. p4.c not reaching.

**Open.**  Bypass via 2 is known.

## `cef_single_def_reaches`

- hash: f92c633f16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the vreg has exactly one def before `before` (or a PARAM with no body defs).

**Needs.**
1. Def count covers every definition (dc built from has_dest only).
2. The one def reaches on every path and is not in a loop re-executed after the other use.
3. PARAM with an entry def has no body assignment.

**Checked by.**
1. ir_opt_build_def_count (du_chains.c), counts dest vregs; non-dest redefinitions (POSTINC pointer update) NOTHING, but those fusions come after this pass (not verified).
2. L219 find_defining_instruction < before.
3. L215-216 plus the entry-def bump in du_chains.c.

**Tried.**  p3.c f4 (pointer advanced in a loop between two `*p+1`): same.

**Open.**  Loop-carried single def: def inside a loop with use before the loop is rejected by `before`; use after a loop is accepted, which is right. Pass order for POSTINC not checked.
