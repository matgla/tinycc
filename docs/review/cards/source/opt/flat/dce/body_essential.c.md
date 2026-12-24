# source/opt/flat/dce/body_essential.c

## `tcc_ir_opt_dead_before_infinite_loop`

- hash: 0623731738
- status: draft
- report: dead-pre-inf-ignores-fall-off-return.md
- by: Claude Opus 5.5, 2026-12-02
- kind: rewrites

**Says.**  From any instruction that cannot reach something observable, control may go straight to an empty infinite loop.

**Needs.**

1. `can_reach[i]` is true when some path from i does something observable.
2. Returning is observable, in all its forms: RETURNVOID, RETURNVALUE, a jump to n, falling off the end.
3. Stores to non-volatile memory are not observable on a path that never returns.
4. An indirect jump or asm is never in the dead part.

**Checked by.**

1. the backward fixpoint.
2. RETURNVOID and RETURNVALUE through `ir_opt_op_is_essential`; a jump to n and falling off the end: NOTHING.
3. `ir_opt_op_is_inf_dead_anchor`; the interrupt handler that reads a non-volatile global is outside C.
4. `IR_FN_IJUMP`; asm through `ir_opt_op_is_essential`.

**Open.**  nothing.

## `tcc_ir_opt_local_only_body_elide`

- hash: 582daa6729
- status: draft
- report: local-only-elide-load-of-pointer-is-local.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  At -O2+, if every side effect of the body is a store/mem* call confined to the frame, NOPs the whole body and leaves one constant (or void) return.

**Needs.**
1. No volatile access, asm, setjmp/longjmp, VLA, unknown call, or static chain in the body.
2. All returns are the same immediate (or all void).
3. Every STORE* writes a frame object, a non-volatile VAR/PARAM, or through a TEMP that always holds a frame address.
4. A TEMP is a frame address only if every def is a LEA of a frame object or ASSIGN/ADD/SUB-imm/MLA of a frame address (a value, not a load from the frame).
5. First arg of every mem*/va call is such a frame address.
6. Pure helper calls (aeabi arithmetic) have no visible effect.
7. Dropping loops is sound (the body terminates).
8. Frame address plus offset stays in the frame (UB otherwise).

**Checked by.**
1. 1022-1044 (op bails), 1000 (static chain), 1127/1136 (volatile)
2. 1045-1063, 1144
3. 1268-1307
4. NOTHING for "value, not a load": lob_is_local_ptr_op (line 36) ignores is_lval; 1226, 1240, 1249 pass loaded operands
5. 1310-1331 (same hole as 4 through lob_is_local_ptr_op)
6. purity.c: tcc_ir_is_pure_aeabi (div by zero called UB)
7. NOTHING (no loop check)
8. NOTHING (UB, not attacked in a valid program)

**Tried.**
- 4: out/b1.c, b5.c, b6.c, a1.c: HIT (report local-only-elide-load-of-pointer-is-local.md); b2/b3/b4/b7 (pointer array/struct member, memset(a[0])) "same" because they lower to VAR/other forms, not this shape.
- 7: out/a3.c (infinite loop under alarm) rejected by the judge (forbidden header); not retried.
- 8: out/a2.c pointer round trip through uintptr_t: same (folded or not reaching, 130 of 203 lines ran).
- a4.c (memset/memcpy first arg through a local pointer array): same.

**Open.**  Loop termination (7) untested; volatile through derived pointers not attacked (unobservable by a valid program); va_arg/va_start path (lines 1084-1087) never ran; 1050-1066 (return merging) and 1311-1330 not run in any program.
- 2026-12-04 (Claude Opus 5.5): body changed (aa5da5d65e -> 582daa6729) by ed35e0e094: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `be_mark_entry`

- hash: 3658037f8e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Sets the entry bit of `s` when `s` is a dead instruction reached from a kept one.

**Needs.**  none beyond the types.

**Checked by.**  Line 29 (range `0 <= s < n`, dead bit); the caller allocates `entry` and `dead` with `(n+7)/8` bits.

**Tried.**  p6, p11 (dead code before `for(;;);`, with a switch and a goto): same.

**Open.**  nothing.

## `lob_is_local_ptr_op`

- hash: a57715b93c
- status: draft
- report: local-only-body-elide-coalesced-phi.md, local-only-elide-load-of-pointer-is-local.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when the operand is an address into the function's own frame: a direct STACKOFF of a non-param local, or a TEMP that `local_ptr` marks.

**Needs.**
1. A direct STACKOFF is not a parameter slot, not a load through a pointer, not an llocal.
2. A TEMP position outside the table (`>= 8192`) is never read.
3. A TEMP's bit is set only if every def of the TEMP derives from a LEA of a local or of a non-volatile param.
4. The address of a non-volatile param is a frame address.

**Checked by.**
1. Line 41.
2. Line 46.
3. NOTHING in this function; the caller's fixpoint (`tcc_ir_opt_local_only_body_elide`, lines 1177-1265) clears a bit on a non-qualifying def, but starts with every TEMP set (line 1174), so a TEMP whose only defs are ASSIGNs of itself or of TEMPs in the same cycle keeps its bit. That is the coalesced-phi report.
4. Caller lines 1215-1217.

**Tried.**  Not reached: in p8, p13, p14 the pass returned 0 in its first scan (the calls arrive as FUNCPARAM and the local stores were already gone), so no program tested this predicate.

**Open.**  Whether a source program can still produce a TEMP cycle without a LEA def at the point this pass runs.

## `ir_opt_pure_call_id_test`

- hash: 4fab71cb50
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether call `call_id` is marked elidable; every out-of-range or negative id answers 0 (kept).

**Needs.**  none beyond the types.

**Checked by.**  Line 54 (id >= 0, byte inside the bitmap).

**Tried.**  p1-p14: same.

**Open.**  nothing.

## `ir_opt_pure_call_id_mark`

- hash: 4909074772
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks `call_id` elidable in a bitmap that it grows (zero-filled) when needed.

**Needs.**  none beyond the types: the caller starts with `NULL, 0` (lines 490-491) and lines 64-72 keep size and byte count equal; `tcc_realloc` aborts on failure.

**Checked by.**  Lines 60-61 (negative id), 64-72 (growth).

**Tried.**  p9 (two double calls, one attribute-pure call, constant return): same.

**Open.**  nothing.

## `ir_opt_callee_is_body_elidable`

- hash: 8a3745e81c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether a FUNCCALL to `callee` may be dropped: a library helper in the pure AEABI / flag-compare / negate lists, or a callee of purity PURE or better.

**Needs.**
1. No callee: keep.
2. The name tables describe library helpers only, never a function of this unit with the same name.
3. Every listed helper has no effect besides its result.
4. Purity >= PURE means no observable effect and no endless effect-free loop.

**Checked by.**
1. Line 80.
2. `ir_opt_helper_table_name` (purity.c:105), used at line 83.
3. NOTHING here; by reading `tcc_ir_is_pure_aeabi` (purity.c:53-66), `ir_opt_is_flag_cmp_helper_name` (purity.c:121-126) and line 90: compares, arithmetic, conversions, negation; the div/mod helpers trap only on a zero divisor.
4. NOTHING here; `tcc_ir_get_func_purity` (func_purity.c:374): a table entry, the pure/const attributes, or the inferred cache for same-unit functions.

**Tried.**  p9 (dmul/ddiv chain, attribute-pure same-unit function): same. Lines 85, 89-91 (flag-compare, fneg/dneg) did not run.

**Open.**  Condition 4 for an inferred-pure function of the unit; a `pure` function written with side effects is the programmer's claim.

## `ir_opt_param_vreg_is_volatile`

- hash: 73ade196dd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether the PARAM vreg at position `param_pos` is a volatile parameter; unknown cases answer 1 (volatile), the safe side.

**Needs.**
1. The live interval exists before it is read.
2. The interval's `is_volatile` is that of the parameter's declared type.
3. PARAM position and position in the parameter list name the same parameter.
4. A parameter found in no way is reported volatile.

**Checked by.**
1. Line 99 (`tcc_ir_vreg_is_valid`).
2. `symtab.c:1410` at vreg creation, for every parameter, stack-passed ones included.
3. NOTHING: lines 112-121 never ran, and the order of `tcc_ir_get_vreg_param` against `sym_first` was not read.
4. Lines 112-113, 119-120.

**Tried.**  p7 (volatile parameter with a direct store, in a body that is otherwise elided): same.

**Open.**  Condition 3.

## `ir_opt_vreg_sym_is_volatile`

- hash: ea52551f93
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether the VAR vreg `vr` is a volatile local; unlike the param predicate, a vreg known in no way answers 0.

**Needs.**
1. The live interval exists before it is read.
2. The interval's `is_volatile` is that of the variable's declared type.
3. A VAR vreg with neither interval nor Sym is not volatile.

**Checked by.**
1. Line 126.
2. `symtab.c:1453` at vreg creation (scalar locals only; arrays, VLAs and structs get no VAR vreg, their accesses carry an address).
3. NOTHING: line 138 returns 0 when the first matching Sym is not volatile and when there is no Sym; also only the first Sym with that vreg is read (line 133-137).

**Tried.**  p7 (volatile local with direct stores, in an elided body): same.

**Open.**  Condition 3; whether two Syms can share one VAR vreg after a later pass.

## `ir_opt_direct_auto_vreg_store_is_local`

- hash: 98909a5edb
- status: draft
- report: local-only-body-elide-coalesced-phi.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether a STORE destination is a direct, non-volatile local or parameter vreg (so the write stays in the frame).

**Needs.**
1. The destination is not a store through a pointer, to a symbol, or to an llocal.
2. It has a vreg, of type VAR or PARAM.
3. That vreg is not volatile (both conditions of the two predicates above).
4. The address of a VAR vreg that passes here never left the function.

**Checked by.**
1. Line 146.
2. Lines 150, 154-158.
3. Lines 155, 157.
4. The caller's first scan, which returns 0 on every op that publishes state (`tcc_ir_opt_local_only_body_elide`), and its pass 2a for pointer stores.

**Tried.**  Not reached (see `lob_is_local_ptr_op`).

**Open.**  Same as `lob_is_local_ptr_op`.

## `ir_opt_operand_is_volatile_sym`

- hash: 8004bcc0ce
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether the operand is a symbol reference to an object declared volatile.

**Needs.**  none beyond the types.

**Checked by.**  Lines 163-166; `irop_get_sym_ex` (tccir_operand.c:1899) returns NULL for any other tag.

**Tried.**  p7: same.

**Open.**  nothing.

## `ir_opt_operand_access_is_volatile`

- hash: c40f2856e8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether an operand names volatile storage in any form: a volatile symbol, an lvalue access marked volatile, or a volatile local / parameter vreg.

**Needs.**
1. A volatile object reached through its symbol is caught by the Sym flag.
2. Every volatile access through a pointer, a member or a cast is an lvalue operand (`is_lval`) carrying the access mark.
3. An operand that is none of these (not lval, no vreg: a direct STACKOFF) never names volatile storage.
4. The vreg forms reduce to the two predicates above.

**Checked by.**
1. Line 177.
2. NOTHING here: line 179 relies on `tcc_ir_access_is_volatile`.
3. NOTHING: line 184 returns 0.
4. Lines 188, 190.

**Tried.**  p7: volatile local, volatile parameter, volatile member through a pointer and directly, volatile global through a pointer and by name, all in bodies with no other effect: same. A dropped volatile store has no visible result in a single-threaded program, so a differing output is not to be expected from this class.

**Open.**  Condition 3: a volatile local scalar lowers to a vreg write (caught), but a volatile array element or volatile member of a local struct written by a direct STACKOFF was not produced in the IR and not tested.

## `ir_opt_vreg_has_def_in_range`

- hash: 0a4832093f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether some instruction in `[start, end]` defines `vreg` as its destination (a store through the vreg is not a definition).

**Needs.**
1. Only instructions that have a destination are visited.
2. A STORE whose lvalue is the vreg is not a def of the vreg.
3. `start` and `end` are inside the instruction array.

**Checked by.**
1. Line 283.
2. Line 285.
3. Callers: `ir_opt_backward_jump_has_cond_exit` line 427 (`0 <= target <= idx < n`).

**Tried.**  p10, p12 (for, while, do-while, break, goto-continue, reset inside the loop): same.

**Open.**  nothing.

## `ir_opt_vreg_has_iv_update_in_range`

- hash: 7016606cc8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether `vreg` is, in the range, `x +/- immediate` with `x` redefined in the range, or an ASSIGN of such a vreg (at most two ASSIGN hops).

**Needs.**
1. Recursion stops: `depth > 2` answers 0.
2. Only a real destination of `vreg`, not a store target, counts.
3. The update is ADD or SUB with an immediate second operand.
4. Its source is redefined in the range.

**Checked by.**  1: line 293.  2: line 302.  3: lines 305-307.  4: line 310 (`ir_opt_vreg_has_def_in_range`).

**Tried.**  p10, p12 (counter copied through a second variable, reset to 0 on a parameter, unsigned counter jumping over its limit): same.

**Open.**  A wrong "yes" only lets the caller elide a body whose every other op it has already found non-essential, so it is harmless unless an essential op is misclassified (see the volatile predicates and `ir_opt_callee_is_body_elidable`).

## `ir_opt_jumpif_uses_iv_update`

- hash: a2ad97761a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether the compare just above the JUMPIF at `jif_idx` reads a counter updated in `[start, end]`.

**Needs.**
1. The scan goes back to the loop head or to 0 and stops at any jump.
2. The first CMP or TEST_ZERO found is the one whose flags the JUMPIF consumes.
3. Either compared vreg qualifies.

**Checked by.**  1: lines 327-333.  2: NOTHING: lines 334-335 take the first compare met, no check that nothing between it and the JUMPIF wrote the flags.  3: lines 338-348.

**Tried.**  p10, p12: same (loops elided, the hosts delete the same loops).

**Open.**  Condition 2; same consequence note as the function above.

## `ir_opt_range_has_iv_update`

- hash: 8b4418a93c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether any TEMP or VAR in the range is `x +/- immediate` with `x` redefined in the range.

**Needs.**
1. Only ADD / SUB with an immediate second operand and a non-store TEMP or VAR destination count.
2. Its source is redefined in the range.
3. The update must belong to the loop the back-edge closes.

**Checked by.**  1: lines 361-374.  2: line 377.  3: NOTHING: lines 437 and 445 pass a target..idx range and take any update in it.

**Tried.**  p10, p12: same.

**Open.**  Condition 3 (harmless under the caller's guarantee, as above).

## `ir_opt_region_has_conditional_exit`

- hash: 59b724596a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether the region holds a JUMPIF and some jump whose target lies outside the region.

**Needs.**  none beyond the types: a fall-through out of the region and a RETURN are not counted, which only gives "no".

**Checked by.**  Lines 392-398.

**Tried.**  p12 (`for(;;){ if (i >= n) break; i++; }`): same.

**Open.**  nothing.

## `ir_opt_successor_enters_range`

- hash: 3bddcf47a4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether successor `succ` is in the range, is in it after skipping NOPs, or is a JUMP into the range.

**Needs.**  none beyond the types: only one JUMP is followed; a longer chain answers "no".

**Checked by.**  Lines 408, 410-412 (bounds `succ < n`), 414-417.

**Tried.**  p10, p12 (break through a second block, goto label inside the loop): same.

**Open.**  nothing.

## `ir_opt_backward_jump_has_cond_exit`

- hash: 1d7e011aff
- status: draft
- report: dead-loop-endless-loops-proven-and-rotated-arm.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether the backward jump at `idx` may be taken as the back-edge of a loop that ends, so that `tcc_ir_opt_useless_function_body` may elide the function instead of keeping it.

**Needs.**
1. The target is in `[0, idx]`.
2. A conditional back-edge whose compare reads a counter, or that closes a range with any counter update, is treated as finite.
3. An unconditional back-edge needs a counter update and a conditional exit in the region, or a JUMPIF in the function with exactly one edge into the loop and a counter compare.
4. Every other op of the function is non-essential.

**Checked by.**  1: line 427.  2: lines 434, 437.  3: lines 445-446 and 449-463.  4: Caller lines 552-556: each op is tested in turn and any other essential op makes the pass return 0; a TRAP (the signed-overflow check of `i++`, p1 dump) comes before the back-edge and stops it.

**Tried.**  p1-p4, p10, p12: for, while, do-while, break, goto-continue, `while (n) n--`, a counter copied through a second variable, a reset to 0 on a parameter, an unsigned counter jumping over its limit, a nested `if` with `return`: all same. Signed loops are kept by their overflow TRAP.

**Open.**  The elided loops have no observable op, so C11 6.8.5p6 covers every program met; the open report names the cases the project still counts as bugs. Lines 460-463 (JUMPIF whose taken edge enters the loop) did not run.

## `ir_opt_reset_elided_body_codegen_state`

- hash: 933751aa60
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  After a body became all NOP: clears the register maps, marks the function a leaf and drops the parked allocations of every parameter.

**Needs.**  none beyond the types: `parameters_live_intervals` holds `next_parameter` entries (grown with it in `ir/state.c`), and the body is all NOP when it is called (lines 567-586, 1342-1356).

**Checked by.**  Lines 474-481.

**Tried.**  p8, p9, p12, p13 (constant returns from bodies with locals, calls and parameters): same.

**Open.**  nothing.

## `ir_opt_op_is_inf_dead_anchor`

- hash: 969b458cf3
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns whether an op has an effect observable without the function returning; jumps and non-volatile direct stores are not anchors, everything else keeps `ir_opt_op_is_essential`.

**Needs.**
1. Jumps have no effect of their own (the caller reroutes the edges).
2. A store to a symbol is observable only if volatile.
3. A direct store to a local or parameter is observable only if volatile.
4. Every other op keeps its essential classification.

**Checked by.**  1: Lines 603-605.  2: Lines 610-613.  3: Lines 616-623, with the two volatile predicates.  4: Line 632.

**Tried.**  p5, p6, p11 (local arithmetic before `for(;;);`, reached through `if` and a switch; a volatile store before the loop keeps the block): same.

**Open.**  Condition 2 is a design choice with a hole: control can leave a self-loop without returning (a signal handler, a `longjmp` to a `setjmp` elsewhere). The IR of p16 / p17 (`g = 1; for(;;);`, `alarm` handler prints `g`) shows `GlobalSym <-- #1 [STORE]` replaced by `JMP` to the sink. Not a judged hit: the judge rejects `signal.h`, and the hosts delete the loop itself (p17: "unclean, prints nothing"), which C11 6.8.5p6 lets them do; with `setjmp.h` and hand-written prototypes tcc -O0 hung with or without the store (v16a, v16b), so the verdict was o0.

## `ir_inf_dead_find_sink`

- hash: 87fcc89a7f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Walks successors from `start` through dead and sink instructions and returns the index of a self-jump sink reached, or -1.

**Needs.**
1. `start` is a dead instruction in `[0, n)`.
2. The stack of `n` ints cannot overflow.
3. Successors are: JUMPIF target and fall-through, JUMP target, otherwise fall-through; returns and TRAP have none.
4. A dead node never has a successor outside dead and sink.
5. A missing sink aborts the pass unchanged.

**Checked by.**  1: Caller lines 897-899 (only bits of `dead`).  2: Lines 681-685 (each node pushed once).  3: Lines 655-671; the caller bails on IJUMP (line 702), and a SWITCH_TABLE is an anchor, never dead.  4: Line 680 skips it; `dead` is "reachable and cannot reach an anchor", which a successor of a dead node also is unless it is a sink.  5: Caller lines 900-903.

**Tried.**  p6, p11: same.

**Open.**  nothing.

## `tcc_ir_opt_useless_function_body`

- hash: 165bfc82ce
- status: draft
- report: dead-loop-endless-loops-proven-and-rotated-arm.md, inlined-main-loses-implicit-return-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  If no instruction has an observable effect, it NOPs the whole body (leaving one `RETURNVALUE #c` when every return gives the same integer constant), resets register and frame state and returns non-zero; otherwise it returns 0.

**Needs.**

1. Every op that writes memory, transfers control out or has another effect is treated as essential, including ops whose lval dest is memory.
2. No volatile access is dropped, whatever op carries it.
3. An elided call has no side effect and always returns (neither endless nor trapping).
4. The PARAMs dropped from essentiality belong only to elidable calls.
5. A loop that is deleted terminates, or C allows assuming that it does.
6. All returns yield the same value: same constant, width, and kind (constant, not a load from a constant address).
7. No path returns anything other than that constant (RETURNVOID, falling off the end).
8. A removed STORE to a parameter is unobservable.
9. The new instruction 0 has a valid operand slot and no stale jump-target mark.
10. The reset prologue and epilogue state stays correct for the ABI (variadic, stack parameters, large frame).

**Checked by.**

1. 208-233, 247-249 by op list; 234-245 STORE. A default or elidable-call op with an lval or symbol dest: NOTHING (254 and 260 return before 267-272).
2. 267-272 for default ops; STORE is essential at 245. Operands of elidable FUNCPARAM and FUNCCALL: NOTHING (return at 254 and 260).
3. 78-94; func_purity.c: tcc_ir_get_func_purity (noreturn), tcc_ir_infer_func_purity (weak, TRAP, volatile). Termination of an inferred-pure callee: NOTHING.
4. 531-543 with 256-261; the impure CALL itself stays essential at 254.
5. 554-555 with 422-467: counter update plus conditional exit only. The constant controlling expression and counter wrap are not checked (open report).
6. 511, 524: value, tag, btype. `is_lval` of the immediate: NOTHING.
7. 502-506 for RETURNVOID. Falling off the end: UB, or an explicit `return 0` for out-of-line main (ret.c: check_func_return).
8. 240-243.
9. 578-583; every other instruction is already NOP.
10. 586-589, 472-481.

**Tried.**

- 1: out/cd.c (call result into global int, long long, float, short, volatile, `*p`): same, but the body was never elided there (563-593 did not run in cd.c).
- 1: out/nest.c, out/psr.c (const/pure struct and complex return through sret): same, bodies kept.
- 2: out/pc.c `vol` (volatile local initialised by abs): the store is still in the asm. A volatile read as an argument cannot be seen by the judge and was not inspected.
- 3: out/spin.c (endless static callee): judge "unclean" (host timeout); the asm keeps the call. Proves little.
- 6: out/lv.c (`*(int*)0x1000` against `0x1000`): asm at -O1 keeps both paths; the returns were merged before this function, so line 524 was probably not reached with an lval.
- 7: out/mn2.c, out/mn3.c same; out/mn4.c hit, but the fault is in the inliner (inlined-main-loses-implicit-return-zero.md).
- 10: out/va.c (variadic, six arguments, 400-byte frame, long long constant): same, elision ran.

**Open.**  Nested functions writing captured variables were not run (clang rejects them, so the judge cannot). Lines 276-467 were read only against the open endless-loop report. Other hits met: out/tc.c, out/tc2.c, and out/pc.c (`f` returns 6 instead of 8 at -O1; TCC_DISABLE_PASS=pure_forward gives 8) are pure-forward-return-not-call-result.md; out/ll.c, ll2.c, ll3.c are local-only-elide-load-of-pointer-is-local.md. No miscompile was traced to this function beyond the known loop report, which was not re-run.

## `ir_opt_op_is_essential`

- hash: 622f8b1196
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 0 only when `q` (at `idx` in `ir`) has no externally observable effect (nor backward/self jump) and may be treated as non-anchoring/elidable by `tcc_ir_opt_useless_function_body` and `ir_opt_op_is_inf_dead_anchor`.

**Needs.**
1. Any jump that can loop (`target <= idx`) returns 1 (caller `tcc_ir_opt_useless_function_body` handles finite-loop exits via `ir_opt_backward_jump_has_cond_exit`).
2. Every instruction that transfers control non-locally, mutates caller-visible/stack state, traps, runs asm, or changes SP returns 1 (except `STORE` directly to a non-volatile `PARAM` under `ir_late_reopt_phase`, or `RETURNVALUE` when caller `useless_function_body` proved uniform constant return).
3. Any call classified non-essential (`FUNCCALLVAL`/`FUNCCALLVOID` with `ir_opt_callee_is_body_elidable`, or `FUNCPARAMVAL`/`FUNCPARAMVOID` whose `call_id` is in `pure_call_ids`) truly terminates without side effects or volatile reads/writes.
4. Any volatile read or write in any operand of `q` (including `FUNCPARAM*` arguments, `FUNCCALLVAL` dest, `STORE`-to-`PARAM` source, `LOAD_INDEXED`/`LOAD_POSTINC` base without `is_lval`, and 4th `accum` operands of `MLA`/`UMAAL`/`FMA`..) returns 1.
5. In `dead_before_infinite_loop` (`ir_opt_op_is_inf_dead_anchor`), `RETURNVOID` is not treated as unobservable on a returning path.

**Checked by.**
1. `body_essential.c:199-207` (`JUMP`/`JUMPIF` with `target >= 0 && target <= idx`).
2. `body_essential.c:208-249` (returns 1 for all listed side-effecting/control/VLA/asm/switch/trap/store ops; `STORE` to non-volatile `!is_lval` `PARAM` under `ir_late_reopt_phase` returns 0 at `:240-244`; `TCCIR_OP_SET_CHAIN` is NOT in the switch — NOTHING).
3. `body_essential.c:250-261` -> `ir_opt_callee_is_body_elidable` (`:78-94`) -> `tcc_ir_get_func_purity` (`func_purity.c:374-456`). NOTHING prevents `tcc_ir_infer_func_purity` (`func_purity.c:216-370`) from marking a `for (;;);` function without stores as `CONST`.
4. `body_essential.c:267-272` checks `has_dest`/`has_src1`/`has_src2` via `ir_opt_operand_access_is_volatile` (`:175-192`), which requires `op.is_lval` (`:179`), missing `LOAD_INDEXED`/`LOAD_POSTINC` base operands (`NOTHING`); `FUNCPARAMVAL`/`FUNCPARAMVOID` (`:256-261`), `FUNCCALLVAL`/`FUNCCALLVOID` (`:250-255`), and `STORE`-to-`PARAM` (`:240-244`) return early before `:267-272` (`NOTHING`); 4th `accum` operand is unchecked (`NOTHING`).
5. `body_essential.c:632` returns 0 for `RETURNVOID`, but caller `ir_inf_dead_find_sink` (`:657-660, 899-907`) aborts if any `dead` entry cannot reach a sink.

**Tried.**
- `out/p10_essential_paths.c`, `out/p11_essential_vol_and_reopt.c` (`same`; 27/36 lines covered, volatile dest `f_vol` kept).
- `out/check_essential.c` (`-O2` vs `-O2 -fno-dce` objdump): confirmed `f_pure_vol` (volatile `vx` passed to `__attribute__((const))` callee) and `f_load_idx` (volatile `p[i]` lowered to `LOAD_INDEXED`) drop their volatile reads at `-O2`, and `f_spin` drops the call to `static void spin(void) { for (;;) {} }` (not judge-`hit` because volatile reads of RAM don't alter stdout and `spin` hangs at `-O0`).

**Open.**  Early returns in `FUNCPARAM*`, `FUNCCALL*`, and `ir_late_reopt_phase` `STORE`, the `op.is_lval` requirement in `ir_opt_operand_access_is_volatile` (`LOAD_INDEXED`/`LOAD_POSTINC`), missing 4th `accum` check, `TCCIR_OP_SET_CHAIN` omission, and purity inference of no-store infinite loops (`spin`).
