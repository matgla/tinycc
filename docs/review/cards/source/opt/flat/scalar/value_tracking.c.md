# source/opt/flat/scalar/value_tracking.c

## `tcc_ir_opt_value_tracking__timed`

- hash: 84eb65c20c
- status: draft
- report: value-tracking-computed-goto-label-not-merge.md, value-tracking-dead-zone-keeps-returned-path-state.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.** Walks the IR linearly, tracks constant VARs, and rewrites reads, arithmetic, compares and helper calls to constants, removing overwritten defs.

**Needs.**
1. Facts are dropped at every block with more than one way in, including `goto *p` labels.
2. Facts of a block do not reach an instruction that block cannot reach (after return, jump, switch, indirect jump).
3. A back-edge target drops facts.
4. A write through an unknown pointer (STORE via TEMP, STORE_INDEXED, post-increment store, block copy, asm) drops address-taken facts.
5. A call drops facts of every variable it can write, including through the static chain.
6. A volatile variable is never a constant.
7. A direct write of an address-taken variable does not make it a constant.
8. A second return of setjmp does not see facts from after the first.
9. A def is NOPed only if no instruction on any path reads it.
10. A fold that removes a CMP has the only reader of its flags.
11. A constant substituted for a read has the width and signedness of that read.
12. An ASSIGN with an immediate source writes the VAR itself, not through it (`dest.is_lval`).

**Checked by.**
1. NOTHING for address-taken labels (`vt_analyze`); 185-199 and 1178 for the other entries.
2. NOTHING: 1196-1197 keeps state after a return; 1190 does not list IJUMP.
3. 151-152 (jumps), 163-164 (asm goto); NOTHING for backward switch-table targets (175-182 only count them).
4. NOTHING for STORE via a TEMP not in `lea_map` (`vt_step_store` 1271-1298) or for other store ops; 1346-1348 covers other STOREs.
5. 1519-1520 (variables stored through LEA); NOTHING seen for the static chain beyond the addrtaken flag.
6. `vt_analyze` 221.
7. 1453, `vt_step_store` 1324, `vt_commit_binop_fold`.
8. NOTHING.
9. 1403, 1485-1487, `vt_step_gen_boundary`; NOTHING for hidden entries (see 1).
10. `block_scan.c: ir_opt_flag_consumer`.
11. `vt_store_covers_var` for stores through LEA; NOTHING seen at 1448-1462 for narrow VARs.
12. NOTHING (1448).

**Tried.**
- 1: `out/hl.c` breaks it (report). `out/ij.c` same. `out/ij2.c` hit only in its last function `m` (= `out/hl.c`, same report); its other four functions agree. `out/hl2.c`, `out/hl3.c` fail through add_reassoc (open report add-reassoc-across-computed-goto-join.md).
- 2: `out/ag1.c`, `out/dz2.c` break it (report). `out/dead.c`, `out/dz.c` same with DCE on.
- 3: no program aimed at a backward switch target.
- 4: `out/us.c`, `out/us2.c`, `out/us4.c` same; earlier passes turn the LEA stores into direct stores.
- 5: nested-function programs rejected (clang has none): not tested.
- 8: `out/sj3.c` unclean (undefined behaviour in the program): not tested.
- 11: `out/ag.c` (narrow and 64-bit arithmetic) same.
- 12: no program.

**Open.** The helper-call folds (1496-1510, 1516-1517) hardly ran or never succeeded; the LEA-through-VAR copy (1436-1440) never ran.
`vt_try_fold_*`, `vt_eval_*` and `ir_opt_eval_const_u64` were not reviewed.

## `vt_handle_arithmetic`

- hash: d0cca4fc44
- status: draft
- report: value-tracking-computed-goto-label-not-merge.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Constant-folds `ADD`/`SUB`/`XOR`/`AND`/`OR`/`SHL`/`SHR`/`SAR`/`MUL`/`MLA` when both inputs are constant (using `state` for `VAR` operands), or substitutes a constant `VAR` `src2` with an immediate, and updates `state` for `dest_pos` and operand defs.

**Needs.**
1. Any `VAR` operand read from `state` (`src1`, `src2`, `accum`) is a direct register/value read of the variable, not an `is_lval` pointer dereference (`*V_ptr`), and `state` entries are invalidated at all merge points (`vt_analyze`).
2. `q` has no fused barrel-shift annotation (`tcc_ir_barrel_shift_at(ir, q) == 0`) when substituting an immediate `src2` or folding.
3. Evaluation width (`is_64`) and result truncation (`btype`) match the instruction's semantics (for `MLA`, 32-bit `dest` wraps at 32 bits; when `src1` is `INT64` and `src2` is `INT32`, `is_64` reflects the 64-bit operation; `SUBST` widens 32-bit bitwise `src2` on `INT64` `src1` to zero-extended `INT64`).
4. If `dest` is `VAR` and overwritten with a folded constant, its previous `def_idx` is killed only if no intervening branch/read needs it (`VT_CLEAR_DEF`).

**Checked by.**
1. NOTHING for `is_lval` in `vt_var_pos` (`value_tracking.c:226-232`, unlike `vt_handle_compare:1033` which checks `src1.is_lval`); NOTHING for `IJUMP` merge invalidation in `vt_analyze` (`value-tracking-computed-goto-label-not-merge.md`).
2. NOTHING — `vt_handle_arithmetic` never checks `tcc_ir_barrel_shift_at(ir, q)` (flat barrel-shift fusion runs later in Phase 2 `run_opt_pipeline`).
3. `vt_handle_arithmetic:901-902` uses `src1` `btype` in branch 1; branch 2a (`963-964`) uses `irop_get_btype(src2)` instead of `src1`/`dest`, and `MLA` (`928-929`) forces `is_64 = 1; btype = IROP_BTYPE_INT64` even for 32-bit `MLA`; `SUBST` (`998-1004`) does not widen `INT32` `val2` for `INT64` bitwise ops.
4. `vt_clear_binop_operands:869-879` and `vt_handle_arithmetic:1010` clear `def` on surviving operands; `vt_commit_binop_fold:855-865` avoids tracking `is_addrtaken` dests and kills prior unreferenced `def_idx`.

**Tried.**
- `out/t13_vt_arith4.c` (`same`, 47/76 lines), `out/t23_vt_mla.c` (`same`, 53/76 lines including `SUBST` at 998-999), `out/t32_vt_mla2.c` (`same`, 47/76 lines; 64-bit shifts/MLA operands were loaded into `TEMP`s before `value_tracking`, so branch 2a `INT64+INT32` and `MLA` 64-bit promotion were not triggered).

**Open.**
- Lines 907-929 (`MLA` fold) and 1002-1003 (64-bit `SUBST`) did not execute; whether any flat pass between Phase 2 (`gens_fusion`) and `memory_group` can leave an `MLA` with a `VAR` `src1` and immediate `src2` or a `VAR` `src2` on an `INT64` shift for `vt_handle_arithmetic` is open.

## `vt_handle_compare`

- hash: b51059fbb0
- status: draft
- report: const-prop-tmp-ignores-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  When a CMP of a tracked-constant VAR with an immediate feeds one JUMPIF or SETIF, it deletes the CMP and makes
the reader a JUMP/NOP or an ASSIGN of 0/1.

**Needs.**
1. The rewritten instruction is the only reader of the CMP's flags.
2. The reader is not entered from elsewhere.
3. The VAR's recorded value holds on every path to the CMP (jumps, switch, asm goto, `goto *p`, code after a return).
4. No store through a pointer, call or asm changed the VAR since the value was recorded.
5. The operand reads the VAR's value (not its address or memory behind it).
6. The value and the immediate are taken at the compare's width and signedness, including a barrel shift on src2.
7. src2 is a plain numeric constant, not a symbol address.

**Checked by.**
1. value_tracking.c:1027 (`ir_opt_flag_consumer`: only an adjacent second reader is refused; a later non-adjacent reader: NOTHING).
2. block_scan.c:239 (`is_jump_target`); whether `&&label` targets carry it was not checked.
3. NOTHING for `goto *p` (`vt_analyze` does not count IJUMP targets) and for code after a return
   (`vt_step_gen_boundary` dead zone keeps the state of the block before the return).
4. NOTHING for a constant set by `vt_mark_dest_const` into an address-taken VAR (not added to `addrtaken_list`).
5. value_tracking.c:1033 / 1072 (`is_lval`); address-of operands rely on the VAR being address-taken and untracked.
6. cond_util.c `evaluate_compare_condition_cmp_annotated` (1045 / 1084); the width of `state.value` itself: NOTHING.
7. value_tracking.c:1036 / 1075 (`irop_is_immediate`); symbols not examined.

**Tried.**  The fold body (1040-1055, 1079-1092) never ran in any judged program: weak.
1. (non-adjacent reader) not attacked.
3. dz.c, dz2.c, pz.c, ar.c, dzf.c (after return): same, fold not reached. cg.c, cgs.c, pcg.c (`goto *p`): same, fold not reached.
3. cgf.c (`goto *p`): hit, but the fault is in const_prop_tmp (report above), not here.
4. at.c (address-taken VAR set by a folded f2iz, changed by a call): same, fold not reached.
6. r1.c, r2.c (unsigned, 64-bit, switch): same, fold not reached.

**Open.**  Which IR gives a non-lval VAR as CMP src1: in the dumps seen, frame VAR reads appear to be skipped at 1033/1072
(inferred from coverage; the flag was not printed). The gaps under 3 and 4 are from reading the code and would matter only
if the fold is reachable. asm goto was not run.

## `vt_try_fold_long_arithmetic`

- hash: 1ad5c5d587
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces a call to `__aeabi_llsl/llsr/lasr/lmul` with an assignment of the constant result when both arguments are known, or turns a shift call with a known count into an IR SHL/SHR/SAR; returns 1 if it rewrote.

**Needs.**
1. The callee is the runtime helper, with its ABI meaning.
2. Params 0 and 1 are this call's own arguments.
3. A value taken from `state` is what the variable holds at the call (no merge, alias write or asm write in between).
4. A value traced by `ir_opt_eval_const_u64` is the one that reaches the call, at the right width and extension.
5. An operand marked as a dereference (`is_lval`) is not taken to equal the pointer's constant.
6. Folding does not drop a volatile access to either argument.
7. arg0 really is 64 bits wide, so forcing `btype = INT64` neither widens a narrow value nor over-reads memory.
8. A count outside 0..63 does not occur in a defined program.
9. The 64-bit product wraps as the helper's does, with no undefined behaviour in the compiler.
10. A constant recorded for the destination VAR is still valid later (not address-taken, not merged with another definition).
11. After lowering to a runtime shift, no old constant remains for the destination.
12. Reading arg0 at the call's position gives the same value as at its FUNCPARAMVAL.

**Checked by.**
1. 531-534: name match on `ir_opt_helper_table_name(callee)` (value_tracking.c: caller). I did not read that function.
2. call_params.c:36-47 (matches call id and param index).
3. value_tracking.c:1180 (`vt_step_gen_boundary`, merge points) for merges; alias and asm writes: not traced to a line.
4. const_eval.c: `ir_opt_eval_const_u64` (volatile, address-taken and single-def tests; width tests only for SHR/SAR/ZEXT; ADD/SUB/MUL/SHL are not truncated).
5. NOTHING (276-278 and 285 do not test `is_lval`).
6. const_eval.c for the traced path; NOTHING for the `state` path (276).
7. NOTHING (569). It relies on the front end emitting these calls only for `long long` shifts (longlong.c: gen_opl).
8. 548-552 and 571 mask with 63; C makes such counts undefined.
9. NOTHING (554 multiplies signed `int64_t`). Wraps in practice on the host.
10. NOTHING in `vt_mark_dest_const` (238-242), unlike the ASSIGN path of the caller, which tests `is_addrtaken` and `var_def_count`.
11. 575-576.
12. The front end puts the FUNCPARAMVALs next to the call. No line here tests it.

**Tried.**
- 3: asm `+r` on the count, `+m` on arg0, pointer writes to arg0 and the count, computed goto loop redefining the count: same.
- 4: parameter redefined on one branch, 32-bit wrap or truncation then widening to 64: same.
- 5: nothing built; a pointer with a constant integer value is not a program the hosts can run.
- 6: `volatile int` count (output only, the access count cannot be seen): same.
- 7: int/signed char widened before the shift, direct `__aeabi_llsl` call with an `int` argument: same.
- 9: `__aeabi_lmul` with a small negative product only (no overflow): same.
- 10: folded shift result later written through a pointer or by a callee and then used as a count; defined on one branch: same (the shift result may never be a VAR destination).

**Open.**
- The lmul fold (554) ran only through a direct user call in out/c.c, with one non-overflowing input. Every other line ran in at least one batch.
- The front end emits the shift helpers only at -Os with a non-constant count; I found no front-end emitter of `__aeabi_lmul`.
- Whether `ir_opt_eval_const_u64` can see an `is_lval` TEMP and return the address (condition 5).

## `vt_try_fold_void_float_compare`

- hash: 82ed349d28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  When a flag-setting `__aeabi_c{f,d}cmp{le,eq}` call with two known arguments is directly followed by a JUMPIF or SETIF, it removes the call and its params and turns that reader into JUMP, NOP or a constant ASSIGN.

**Needs.**
1. The callee is the runtime helper, not a unit function with the same name.
2. Both operands taken are this call's params 0 and 1.
3. A known value is the value the argument has at the call on every entry (merge, back edge, `goto *p`, asm goto, switch, longjmp).
4. The operand reads the VAR itself, not memory through it (`is_lval`).
5. The 32 or 64 bits of the constant are the argument's float or double representation.
6. The condition token is read with the soft-float flag convention (not the DCP RCMP one).
7. Unordered operands give the result the runtime flags would give, also for inverted conditions.
8. The instruction at i+1 is the only reader of these flags.
9. The instruction at i+1 is reached only from the call (it is not a jump target).
10. The constant recorded for a VAR SETIF destination stays true (not address-taken, volatile, or defined again on another path).
11. Rewriting the branch leaves the pass's block state and dead-store tracking valid.

**Checked by.**
1. 739 (`ir_opt_helper_table_name`).
2. 745 (`ir_opt_get_call_param_operand` matches call id and index).
3. 748-750 read `state`; kept by `vt_step_gen_boundary` (merges) and the `var_def_count` test on immediate ASSIGN in `tcc_ir_opt_value_tracking__timed`. NOTHING for `goto *p` targets, and the STORE and arithmetic paths that record constants do not make the `var_def_count` test.
4. NOTHING (`vt_operand_const` does not test `is_lval`).
5. 753-776 pick the width from the helper name; the bits come from the front end. No test of the operand's btype.
6. `ir/gen/float.c`: DCP compares stay inline, so they are not calls (read from the comment and the code there, and seen in the code for a double compare).
7. 780-786 (`nan_compare_branch_result` returns -1 for GE/GT/UGE/UGT).
8. NOTHING (`const_prop_tmp.c` uses `ir_opt_flag_consumer` for the same fold, which rejects a second reader).
9. NOTHING (`ir_opt_flag_consumer` tests `is_jump_target`; line 733 does not).
10. NOTHING (816 calls `vt_mark_dest_const`, which tests only the vreg type and range).
11. `vt_step_gen_boundary` clears after the new JUMP; a removed JUMPIF only leaves extra merge marks.

**Tried.**
- 3: `goto *tab[]` loop with float and double reassigned after the compare (e.c, f.c), one-def variant and asm goto (i.c): same, but the fold's rewrite did not run in these. setjmp with an unchanged local, switch fallthrough (g.c): same.
- 3: the first computed-goto program (a.c) was o0: known report codegen-drops-reload-at-address-taken-label.md (code shows no reload of `x` at the label).
- 4: `*p < 1.0f` with null `p` on a dead path (d.c): same. Absolute-address `p` (m.c, code read only, -std=c11, -O1/-O2): the load is kept, the param is a TEMP deref.
- 7: ordered, negated and `!=` NaN compares (b.c, h.c): same.
- 8, 9: no program built that gives a second reader or a jump to the reader.
- 10: SETIF folds ran only through b.c; no program made a VAR destination.
- 11: taken and not-taken folds followed by redefinitions of the same variable (h.c): same.

**Open.**  4, 8, 9, 10 are unguarded here and were attacked weakly or not at all. Line 792 never ran. The computed-goto programs did not reach the rewrite, so condition 3 is not tested for hidden entries.

## `vt_eval_soft_float`

- hash: ac75465880
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Evaluates one soft-float helper (add/sub/mul/div, int<->float, f<->d, copysign) on constant bit patterns with host float arithmetic; 0 when it will not fold.

**Needs.**
1. Division by zero is refused (the runtime result is not the host's).
2. Host float arithmetic equals the ARM helper's result: round-to-nearest, no excess precision, no FMA contraction.
3. Float-to-int conversion only on in-range values (out of range is UB in C, saturating in the ARM helper).
4. NaN results carry the ARM helper's NaN bits (0x7FC00000), not the host's.
5. The caller's `kind` and `nargs` agree; a 2-arg kind reads `a1`.

**Checked by.**
1. lines 646 and 654 (`+0.0` only; `-0.0` divisor folds to a signed infinity, which is what ARM gives).
2. x86-64 SSE double/float, no x87; the file is built without -ffast-math (not re-verified).
3. NOTHING (C-level UB in the program, so the judge cannot test it).
4. NOTHING.
5. vt_try_fold_soft_float: `vt_soft_float_kind` table, line 694-698.

**Tried.**  3: no valid program exists. 4: `inf - inf` read back as bits (out/b1.c): the hosts disagree among themselves (0xFFC00000 vs 0x7FC00000), judge says unclean; not settled.

**Open.**  NaN sign of a folded invalid operation (4) when the compiler runs on x86-64 and the target is ARM; the fold would give 0xFFC00000 where the helper gives 0x7FC00000. No valid test found.

## `vt_try_fold_soft_float`

- hash: f8f4e603aa
- status: draft
- report: vt-soft-float-fold-const-on-addrtaken-var.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces a call to a soft-float helper whose arguments are constants by an ASSIGN of the folded value (32-bit immediate or f64 pool constant) and records the destination as constant.

**Needs.**
1. The callee is the real helper (name from `ir_opt_helper_table_name`).
2. Each argument is a constant at the call (immediate, or a tracked VAR constant of the current generation).
3. The result width matches the destination width (`irop_is_64bit(call_dest)`).
4. Recording the destination as constant is allowed only if it cannot be changed behind the pass's back: not address-taken, not volatile, not multiply defined under control flow (the ASSIGN path tests all three, lines 1453-1457).
5. The folded call's parameter instructions are dead (NOPed by `vt_rewrite_call_as_assign`).

**Checked by.**
1. line 689-690, 694.
2. `vt_call_arg_const` / `vt_operand_const`.
3. line 702-710.
4. NOTHING: `vt_mark_dest_const` (line 713) sets the constant for any VAR dest.
5. vt_rewrite_call_as_assign line 249.

**Tried.**  4: out/vt_softfloat_addrtaken.c, judged "hit": `x = y * 2.0f; float *p = &x; *p = y + 1.0f; return (int)x;` prints 7 at -O1/-O2/-Os, 4 elsewhere. New bug, see report.

**Open.**  The long-compare/long-arith/bswap/classify folds call the same helper and probably share the fault; not tried. The volatile and the `var_def_count` halves of 4 not tried separately.

## `vt_clear_def_if_var`

- hash: f24dde8262
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the pending constant definition of a VAR as read (so it is not NOPed later); safe direction.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `vt_eval_int_binop`

- hash: 92f94451b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards to `ir_opt_const_binop` (shared fold); 0 when the instruction must stay (shift count out of range).

**Needs.**  The shared fold refuses shifts outside [0, width) and wraps at the width given by `is_64`.

**Checked by.**  source/opt/util/const_eval.c: ir_opt_const_binop (not read here); callers re-wrap 32-bit results at lines 939-940 and 986-987.

**Tried.**  nothing; a wrapper.

**Open.**  The callee is outside this group.

## `vt_commit_binop_fold`

- hash: 6ca80bcbb5
- status: draft
- report: vt-asm-goto-kills-live-def.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites the instruction as an ASSIGN of the folded constant (imm32 or i64 pool) and updates the destination's tracked state: invalidate if address-taken, else NOP the previous constant def and record the new one.

**Needs.**
1. The result is at the width of the destination (caller wraps it).
2. An address-taken dest is not tracked.
3. A previous constant def is dead only if nothing read it and no branch (incl. asm goto) leaves between it and this def.
4. src2 is cleared.

**Checked by.**
1. callers lines 939-940, 986-987.
2. line 855.
3. `VT_HAS_DEF` cleared by readers (`vt_clear_def_if_var`, VT_CLEAR_DEF); the branch part is NOTHING for asm goto: the open report.
4. line 850.

**Tried.**  3: covered by the open report (it names this function too); not re-reproduced.

**Open.**  The imm32 path stores `btype` of src1 while the pool path stores an i64 with the same btype: a 32-bit btype with a result that does not fit cannot happen after the wrap.

## `vt_clear_binop_operands`

- hash: 2b61d3973c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For an unfolded binop, marks src1's and the MLA accumulator's pending defs read and invalidates the dest.

**Needs.**  none beyond the types

**Checked by.**  trivial (clearing defs and invalidating are the safe direction)

**Tried.**  nothing

**Open.**  nothing

## `vt_set_src1_const`

- hash: 8b341d83f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Puts a constant into src1: imm32 if it fits, else an i64 pool operand, with the given btype.

**Needs.**  The value is already at the width and extension of `btype`.

**Checked by.**  callers: `vt_fold_const_var_src1` takes the tracked value as stored and the btype of the operand it replaces.

**Tried.**  nothing

**Open.**  A narrow (8/16-bit) VAR whose tracked constant is not the reader's extension was not tried.

## `vt_invalidate_addrtaken_consts`

- hash: e3d31e89d1
- status: draft
- report: vt-soft-float-fold-const-on-addrtaken-var.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At a call or an unknown store, drops the constants of address-taken vars: those in the recorded list, or all of them after overflow.

**Needs.**
1. Every address-taken var that is const in the state is in the list (or the overflow flag is set).
2. The list is reset when the state is (merge, dead zone).

**Checked by.**
1. NOTHING: only `vt_step_store` (line 1282-1288) adds to the list. A const set by `vt_mark_dest_const` is never added, and the ASSIGN path invalidates instead; hence the new bug.
2. vt_step_gen_boundary lines 1183-1184, 1224-1225.

**Tried.**  1: the soft-float program (the stale constant survives a later aliased store and a call).

**Open.**  nothing else.

## `vt_set_const_def_killing_prev`

- hash: 1da01befa1
- status: draft
- report: vt-asm-goto-kills-live-def.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Records a constant def for a VAR and NOPs the previous constant def of it if still unread.

**Needs.**  As `vt_commit_binop_fold` 3: the previous def is not read by anything, including the other edge of a branch between them.

**Checked by.**  `VT_HAS_DEF` generation (`vt_def_gen`, bumped at JUMPIF, merges, dead zones); asm goto edge: NOTHING (open report).

**Tried.**  Covered by the open report.

**Open.**  nothing else.

## `vt_fold_const_var_src1`

- hash: c04265ee2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces a VAR src1 whose constant is tracked by that constant, optionally turning the instruction into an ASSIGN.

**Needs.**
1. The tracked constant is the variable's current value (see the new bug: it was stale there).
2. LOAD/ASSIGN-to-temp forms may drop src2 and become ASSIGN (the dest's btype stays).
3. Width of the replaced operand is kept.

**Checked by.**
1. state maintenance by the pass; NOTHING for the soft-float dest path (new bug, found through this function's substitution at the PARAM).
2. callers' conditions, lines 1471-1480.
3. line 1164 takes btype from src1.

**Tried.**  1: the soft-float program reaches this function at `PARAM0 V0`.

**Open.**  Narrow dests: LOAD of a char VAR folded to a 32-bit constant, not tried.

## `vt_step_gen_boundary`

- hash: d764706b3d
- status: draft
- report: value-tracking-computed-goto-label-not-merge.md, value-tracking-dead-zone-keeps-returned-path-state.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At instruction i, opens a new generation (forgetting constants, defs, LEA maps, address-taken list) at merge points and after a JUMP/RETURN/SWITCH_TABLE, with an exception for a jump to the next real instruction and for the dead zone.

**Needs.**
1. Every instruction with another entry than fall-through is a merge (`is_merge`).
2. After an unconditional transfer, the next instruction starts empty unless it is only reached by that transfer's skip over NOPs.
3. The dead zone after RETURN keeps state only if no other edge enters.

**Checked by.**
1. vt_analyze (backward jumps, forward counts, asm goto, switch table); NOTHING for `&&label` entries: open report.
2. lines 1190-1229.
3. NOTHING for a target after a return: open report.

**Tried.**  Both are open reports; not re-reproduced. setjmp second return (returns-twice): no guard in the function; not tried.

**Open.**  returns-twice (setjmp) re-entry has no guard in this file.

## `vt_step_lea`

- hash: 7fdadb2b35
- status: draft
- report: vt-soft-float-fold-const-on-addrtaken-var.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records `T <- &V` in the LEA map when dest is a TEMP and src1 a VAR.

**Needs.**  Every address held for a store is mapped, or the store invalidates conservatively elsewhere.

**Checked by.**  NOTHING for `V2 <- &V0` (dest VAR): the map is left empty and the later store through `T0 <- V2` is ignored by `vt_step_store`; only safe because address-taken vars are not tracked as constants, which the soft-float path breaks.

**Tried.**  The soft-float program has exactly this IR (`V2 <-- &V0`, `T0 <-- V2`).

**Open.**  With a non-const store source an unmapped aliased store is an `else` branch with no invalidate at all (line 1271-1298 falls through when the map misses): not tried except through the new bug.

## `vt_store_covers_var`

- hash: 8e6debe7aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when a store of this btype writes the whole VAR (32-bit store to a 32-bit scalar, 64-bit to a long long; not float/complex/struct).

**Needs.**  "No" is safe (the caller invalidates); a "yes" needs the interval flags and btype to be exact.

**Checked by.**  lines 1260-1263.

**Tried.**  nothing. Verification (2026-12-09): no judged program ran it (c1.c, c2.c added: same, they run the other 13 functions). Its only caller (vt_step_store line 1279) needs `T <- &V; *T = imm` at value_tracking, and an earlier pass already rewrites every such store into a direct `V <- imm` (checked in the IR of `*(int *)(char *)&x = 6` and `int *p = &x; p[0] = 5`), so no 32-bit store reaches it. Rework (Opus, 2026-12-10): out/w1.c ran 5 of 6 lines (not 1261, the float/struct/complex refusal): a store through &V into a 16- or 8-bit variable, written through the other signedness (`unsigned short x; *(short *)&x = -1`, the same with signed char / unsigned char, and under a branch) is the shape that survives to value_tracking as `T <- &V; *T = imm` (the earlier passes rewrite only a store of the variable's own width); the 16/8-bit store is not a 32-bit one, so it answers no and the caller invalidates V: same at every level.

**Open.**  The "yes" answer (a 32-bit store through &V of a 32-bit V) is not reached by any program: that store is already a direct `V <- imm` at value_tracking. `vi->is_float` excluded: a float VAR stored through a pointer only invalidates.

## `tcc_ir_opt_value_tracking`

- hash: 0b0781a920
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass entry: skips when disabled, otherwise runs the timed body.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  nothing

**Open.**  nothing

## `vt_fname_match`

- hash: 765f262d28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True iff fname is non-NULL and equals name.
**Needs.**  none beyond the types.
**Checked by.**  strcmp, NULL test line 114. Matches by name only: whether the symbol is the library function is left to callers (see vt_try_fold_float_classify).
**Tried.**  trivial.
**Open.**  nothing.

## `vt_var_pos`

- hash: a00aaea8d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  VAR position of an operand's vreg, else -1.
**Needs.**  none beyond the types.
**Checked by.**  lines 229-231.
**Tried.**  trivial.
**Open.**  nothing.

## `vt_mark_dest_const`

- hash: 43ea3eae62
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records value as the known constant of a VAR call destination.
**Needs.**  1. dest is a VAR with position in range. 2. value is what the rewritten ASSIGN stores, at the dest width.
**Checked by.**  1. lines 238-241. 2. caller vt_fold_call_to_const passes the same result as the immediate.
**Tried.**  bswap64/bswap32 folds (c.c same, did not reach the folds; d.c is unclean: the hosts disagree on its isinf line, so it proves nothing; d2.c, d.c without isinf/isnan, is same but does not reach the bswap fold either). Verifier (claude-opus-5-5): sf.c (soft-float calls with constant args folded) ran 7 of 7 lines, same; e.c (hit, vt-isinf-fold-by-name-returns-minus-one.md) reaches it through vt_fold_call_to_const.
**Open.**  For a 64-bit dest with btype INT32 immediate the stored state value is the 64-bit result; fits.

## `vt_rewrite_call_as_assign`

- hash: 0f233c860b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns a FUNCCALLVAL into `dest = src`, NOPs its params, drops src2.
**Needs.**  1. all params of this call are removed with it. 2. dest operand kept. 3. src's width matches dest. 4. dest's old constant state is dropped by the caller.
**Checked by.**  1. ir_opt_nop_call_params. 2. line 248/251. 3. NOTHING here (callers choose btype; bswap64 passes INT32 imm, sign-extended when it fits int32). 4. only divmod (408) and the const-marking path; lcmp/float-compare folds do NOTHING, but those calls are not reachable (dest is a TEMP; cfcmple is a flags call).
**Tried.**  bswap64 with results 1, 0xFFFFFFFF80000000.., all ones (d.c): unclean (hosts disagree on its isinf line), not same; lcmp program (a.c, b.c): the call is never emitted. Verifier: lcmp.c (explicit __aeabi_lcmp/ulcmp calls, stated output) and sf.c ran 8 of 8 lines, same.
**Open.**  4 for the lcmp/cmp folds is unreached, not proven safe.

## `vt_make_int_imm`

- hash: 1fe09998b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  An immediate operand for result: IMM32 if it fits int32, else a pooled I64.
**Needs.**  1. a sign-extended IMM32 means the same value at the use width. 2. an IMM32 with btype INT32 is fine for a 64-bit dest.
**Checked by.**  1. line 259. 2. NOTHING explicit; bswap64 results that fit int32 are sign-extensions by construction.
**Tried.**  bswap64 of 0x0100..00 (result 1) and of ~0 (result -1) in d.c: unclean (hosts disagree on its isinf line), and d2.c (the bswap part alone) does not reach the fold. Ran under e.c (hit, the isinf fold calls it via vt_fold_call_to_const).
**Open.**  line 261 (I64 path) not run by the judge.

## `vt_operand_const`

- hash: 4cff8b7daa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether an operand is a known constant (immediate, tracked VAR, or evaluated), and its value.
**Needs.**  1. a lval operand (a load) is not its vreg's value. 2. tracked state is valid at i. 3. width of the value is the operand's.
**Checked by.**  1. irop_is_immediate/state lookups ignore is_lval at 273-276 for a VAR: NOTHING here; ir_opt_get_call_param_operand yields param values (non-lval for tracked consts). 2. caller (state follows linear flow; known open reports on labels/dead zones). 3. NOTHING.
**Tried.**  isinf/isnan on a folded double var (e.c): same/hit by another cause.
**Open.**  lines 275-279 (tracked VAR path) and 285-288 (eval) not exercised; lval-VAR operand not tried.

## `vt_resolve_copy_root`

- hash: 6f80e8a31d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows ASSIGN/STORE defs back from vr (up to 8) to the root vreg.
**Needs.**  1. the root is not redefined between the copy and the use at i. 2. defs are looked up at the copy's index, not at i.
**Checked by.**  1. NOTHING (it asks for the def of svr before i, not before the copy). 2. NOTHING.
**Tried.**  `a = x; x++; lcmp(a, x)` (a.c, b.c): the lcmp call is not generated by this front end. Verifier: lcmp.c calls __aeabi_lcmp/__aeabi_ulcmp explicitly (stated output): 12 of 12 lines ran, same; copies taken before x is redefined (`a = x; x = x + k`, in a loop, `b = a`) did not resolve equal (lines 361-363, the same-vreg fold, did not run), and four more such shapes run at -O0/-O1/-O2/-Os gave the right -1.
**Open.**  An explicit __aeabi_lcmp call reaches it (lcmp.c); a copy whose root is redefined before the call was not seen to resolve equal (value_tracking appears to see renamed vregs), so the suspected miscompile is unproven.

## `vt_fold_call_to_const`

- hash: 17d5b03614
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites the call to ASSIGN dest=imm and records dest as constant.
**Needs.**  1. result is right for the callee. 2. btype fits dest.
**Checked by.**  1. each caller (bswap ok; classify -1 for -inf is wrong, see bug). 2. NOTHING.
**Tried.**  e.c.
**Open.**  nothing.

## `vt_try_fold_long_compare`

- hash: c72e4d5352
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds __aeabi_lcmp/ulcmp with constant args, or with same root vreg, to -1/0/1.
**Needs.**  1. callee really is the helper. 2. same-root means equal values at the call (see vt_resolve_copy_root). 3. dest state invalidated.
**Checked by.**  1. name only. 2. NOTHING. 3. NOTHING (line 351/363 return with no invalidate; caller `continue`s past tail).
**Tried.**  a.c, b.c with long long compares: the front end emits CMP, not the call. Verifier: lcmp.c (explicit helper calls, stated output) ran 18 of 21 lines incl. the constant fold (h: ulcmp(5, 0xFFFFFFFF00000000) = -1), same; the same-root fold (361-363) never fired.
**Open.**  2 and 3 suspicious but unreachable by my programs.

## `vt_try_fold_long_divmod`

- hash: e0cb93dac6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds 64-bit divmod helpers on two immediates.
**Needs.**  1. val1 != 0. 2. no INT64_MIN/-1. 3. signedness/div-vs-mod per name. 4. dest state invalidated.
**Checked by.**  1. 389. 2. 395. 3. 392-402. 4. 408-409.
**Tried.**  not reached (divisions fold earlier).
**Open.**  lines 382-410 not run.

## `vt_try_fold_float_compare`

- hash: cba644bdb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds cfcmple/cdcmple/..eq FUNCCALLVAL with constant args to -1/0/1, leaving NaN to runtime.
**Needs.**  1. NaN excluded. 2. cmpeq vs cmple semantics same. 3. dest invalidated. 4. flags effect of the call not needed.
**Checked by.**  1. 433. 2. NOTHING (cmple and cmpeq folded the same; for non-NaN equal). 3. NOTHING. 4. NOTHING.
**Tried.**  not reached; these calls are generated as flag-setting calls, handled elsewhere.
**Open.**  all of 423-438.

## `vt_try_fold_bswap`

- hash: 20432a7c9b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds __bswapsi2/__bswapdi3 with a constant arg.
**Needs.**  1. correct byte swap. 2. btype INT32 for a 64-bit result fits sign-extended.
**Checked by.**  1. 465-475. 2. vt_make_int_imm.
**Tried.**  d.c with several constants: hosts differ only via isinf in the same file (unclean); not re-judged separately.
**Open.**  bswap folds not confirmed run by the judge.

## `vt_try_fold_float_classify`

- hash: e5ffb45718
- status: draft
- report: vt-isinf-fold-by-name-returns-minus-one.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds isinf/isnan/finite (f and d, several names) with a constant arg to a constant.
**Needs.**  1. callee is the library function. 2. result equals the callee's (isinf -1 vs 1). 3. arg width: float vs double chosen by name. 4. isinf name taking a float arg.
**Checked by.**  1. name only. 2. NOTHING: line 512 gives -1 for -inf, lib/builtin.c isinf gives 1. 3. name. 4. name.
**Tried.**  e.c: hit.
**Open.**  `isnan`/`finite` against user definitions; float versions.

## `vt_soft_float_kind`

- hash: 356220b034
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Table lookup from helper name to kind and arg count; narrowing kinds 9/10 only when ir_post_float_narrow.
**Needs.**  none beyond the types.
**Checked by.**  table and line 607.
**Tried.**  trivial.
**Open.**  nothing.

## `vt_call_arg_const`

- hash: 4c730a3de4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Constant value of call argument arg_i, if known.
**Needs.**  the param operand found is for this call.
**Checked by.**  ir_opt_get_call_param_operand.
**Tried.**  e.c ran it (isinf not through this path); same.
**Open.**  nothing.

## `vt_analyze`

- hash: 0d5de07c04
- status: draft
- report: value-tracking-computed-goto-label-not-merge.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes per-function metadata for `value_tracking`: `max_vreg`, `max_tmp`, `is_merge` bitset, `var_def_count` (capped at 2), `is_addrtaken` (`addrtaken || is_volatile`), and `has_control_flow` / `has_vla` / `has_prefetch` / `has_ijump`.

**Needs.**
1. `max_vreg` and `max_tmp` bound every `VAR`/`TEMP` position accessed in `value_tracking` (including 4th operands like `MLA` accumulator and `SELECT` condition).
2. `is_merge` marks every instruction reachable via more than one incoming edge, any backward edge, function entry (if also branched to), or any indirect/computed-goto target (`IJUMP`).
3. `var_def_count` counts every instruction that may write a `VAR` (including `INLINE_ASM` outputs).
4. `is_addrtaken` marks every `VAR` that is volatile or whose address is taken in `ir` (`interval->addrtaken || interval->is_volatile`).

**Checked by.**
1. `vt_analyze:129-141` scans slots `0..2` (`dest`, `src1`, `src2`); 4th operand (`accum`/`SELECT`) must already be defined in slots `0..2` unless uninitialized.
2. `vt_analyze:144-200` counts `JUMP`/`JUMPIF`, `INLINE_ASM` goto targets, `SWITCH_TABLE` entries/default, and fall-through (except `JUMP`/`RETURN`/`SWITCH_TABLE`); `SWITCH_TABLE` backward/entry-0 targets without `pred_count > 1` are not specially marked, and `IJUMP` (`&&label`) targets are NOT marked in `is_merge` (`value-tracking-computed-goto-label-not-merge.md`).
3. `vt_analyze:206-214` checks `has_dest` and `tcc_ir_op_dest_vreg`; verified in `out/t27_asm_vt.ir` that `INLINE_ASM` output sets `dest_vreg` (`has_dest`).
4. `vt_analyze:220-222` reads `interval->addrtaken || interval->is_volatile` rather than scanning `LEA` directly (depends on `const_var_prop`'s `refresh_stale_var_addrtaken` accuracy; see `const-var-prop-mla-accum-lea-judged-dead.md`).

**Tried.**
- `out/t15_cmpf_switch.c` (`same`, 64/74 lines), `out/t30_cov.c` (`same`, 65/74 lines including `VLA` and loop), `out/t27_asm_vt.c` (`same`, `INLINE_ASM` output).

**Open.**
- Lines 157-164 (`asm goto`) and 193 (`PREFETCH`) were not exercised.

## `vt_step_store`

- hash: dc80598bf0
- status: draft
- report: vt-step-store-unknown-temp-skips-addrtaken-invalidation.md
- by: Antigravity, 2026-12-18 (updated)
- kind: fact

**Says.**  Updates `value_tracking` constant and `lea_var_map` state on `TCCIR_OP_STORE`: tracks constant stores through `lea_map`-backed `TEMP`s or direct non-addrtaken `VAR`s, propagates `lea_var_map` aliases, and invalidates tracked address-taken constants on unknown pointer stores.

**Needs.**
1. In the `TEMP` store path (`1271-1298`), `tmp_pos` still holds `&var_pos` (not redefined since `LEA`), `src1` is a plain immediate (not `SYMREF`), `var_pos` is not `volatile`, and `dest` is not `volatile` (if `var_pos` is `volatile`, `VT_SET_CONST` must not run).
2. If `dest` is a `TEMP` pointer NOT in `lea_map` (or `tmp_pos > c->max_tmp`), all tracked `addrtaken` constants are invalidated via `vt_invalidate_addrtaken_consts(c)`.
3. In the direct `VAR` store path (`1300-1345`), if `lea_propagated` becomes 1 (`dest` receives `&V_y`), any prior constant state on `dest_pos` is invalidated.
4. `src1` `VT_CLEAR_DEF` runs whenever `src1` is a `VAR` read by the store (not only in `else if (dest_pos >= 0 ...)`).

**Checked by.**
1. `vt_store_covers_var:1257-1264` checks `!vi->is_float && !vi->is_complex && !vi->is_struct` and width (`INT64` vs `INT32`), but does NOT check `vi->is_volatile` (`t05_vt_store2.ir` shows `T1 <-- #42` folding a `volatile int` load); `vt_step_store:1279` checks `irop_is_immediate(src1)` without `!irop_is_sym(src1)` (though `irop_is_immediate` is false for `SYMREF`).
2. NOTHING — `vt_step_store:1271-1349` enters the `if (addr_vr is TEMP)` branch, skips `lea_map` when `gen != vt_lea_gen`, and bypasses `else { vt_invalidate_addrtaken_consts(c); }` (confirmed miscompile in `out/t09_vt_store3.c`, `vt-step-store-unknown-temp-skips-addrtaken-invalidation.md`).
3. NOTHING — `vt_step_store:1315` guards `VT_INVALIDATE` inside `if (!lea_propagated ...)`, leaving any prior constant in `state[dest_pos]` alive if `V_p` receives a `lea_map`-tracked `TEMP`.
4. `src1` `VT_CLEAR_DEF` now runs unconditionally at the end of `vt_step_store` (`value_tracking.c:1344-1349`) whenever `src1` is a `VAR`, including `*T_ptr = V_x`. Also `dest.is_lval` is checked before taking the `TEMP`-pointer `lea_map` path (`value_tracking.c:1272`).

**Tried.**
- `out/t09_vt_store3.c` (`hit` at `-O1/-O2/-Os`, `value_tracking`: `test_unknown_temp_store` returns `10` instead of `20`), `out/t13_vt_arith4.c` (`same`, `uintptr_t p = 0; p = (uintptr_t)&y;`), `out/t23_vt_mla.c` (`same`, 19/43 lines).

**Open.**
- Lines 1287 (overflow of `VT_MAX_ADDRTAKEN`), 1294, 1306-1311 (`lea_var_map` propagation), 1320 (`has_prefetch`), 1330, 1336, 1339-1343 were not hit; whether a `VAR` stored through `*T_ptr` can have its earlier constant def erroneously NOPed by a later `VAR` redef (missing `VT_CLEAR_DEF` on `src1` in branch 1) is open.
