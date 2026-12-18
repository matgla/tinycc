# source/opt/ssa/dce/dce.c

## `dce_instr_reads_volatile`

- hash: 63d3edcc00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09 (merged into dce.c 2026-12-17)
- kind: fact

**Says.**  Returns 1 if the instruction accesses volatile memory or names a volatile VAR/PARAM as src1 or src2.

**Needs.**
1. Every volatile memory access in `q` is flagged by tcc_ir_instr_access_is_volatile.
2. Every volatile variable named as a source is found by tcc_ir_operand_names_volatile_var.

**Checked by.**
1. volatile_access.c: tcc_ir_instr_access_is_volatile. It returns 0 early when `func_has_volatile_access` is clear, so it relies on that flag being set.
2. src1 and src2 only. A volatile variable in the dest operand is not tested here. That is fine for a store through a pointer, and the lval check in the first call covers it.

**Tried.**  p1.c and p2.c (in out/): volatile-valued stores overwritten by later stores to globals, locals and arrays. Both judged "same" and neither ran this function, so they prove nothing. out/p3.c (added by the verifier: global, global member, global array element and local-array overwrites, one fed by a volatile load) ran lines 18-20 and 26 (the "not volatile" answer, stores removed), judged "same"; the "volatile" returns (21-25) were not reached, since the volatile load is a separate instruction from the store it feeds. No bug found by reading.

**Open.**  Whether `func_has_volatile_access` is set in every function that has a volatile variable. Not confirmed.

## `sl_temp_has_live_uses`

- hash: 5eb7555188
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09 (merged into dce.c 2026-12-17)
- kind: fact

**Says.**  Returns 1 if the temp has a PHI use or a use in a non-NOP instruction, or if it has no vinfo. Returns 0 only when all its uses are NOPs.

**Needs.**
1. An unknown or out-of-range vreg is treated as live.
2. The use list is complete and current, and uses NOPed by earlier rewrites are really dead.

**Checked by.**
1. A missing vinfo returns 1.
2. NOTHING in this function. It relies on the use-def info being kept up to date by its callers.

**Tried.**  p1.c and p2.c ran lines 31-42 except 33 and 37 (the missing-vinfo return and the PHI use). Judged "same".

**Open.**  Stale use lists after rewrites in the same pass.

## `sl_store_byte_width`

- hash: 97e73f1b2b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09 (merged into dce.c 2026-12-17)
- kind: fact

**Says.**  Maps a btype to its store width in bytes. Returns 0 for any other type, which callers treat as unmodelled.

**Needs.**  none beyond the types.

**Checked by.**  The default case returns 0, and the callers shown in code.md (dead_global_stores.c) reject 0.

**Tried.**  Nothing beyond p1.c and p2.c (INT32 only).

**Open.**  nothing

## `dce_temp_worklist`

- hash: a07c1e5b68
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10 (merged into dce.c 2026-12-17)
- kind: rewrites

**Says.**  NOPs every instruction whose TEMP result has no uses (and has no side effect), then cascades to the operands that became unused; returns the number removed.

**Needs.**
1. use_count of a temp counts every reader: src1, src2, MAC accumulator, a STORE lval dest, phi operands.
2. def_instr is the (last) definition of exactly this temp (stale/zero-filled vinfo must not kill another instruction).
3. Volatile accesses (reads and writes) are never removed.
4. Ops with side effects (calls, stores, atomics, flag/mem writers) are never removed, except a non-lval STORE and pure/readonly library helper calls.
5. A pure helper name means the library function, not a user function of this unit.
6. Removing a FUNCCALLVAL leaves no orphan FUNCPARAMVAL that a later call would pick up.
7. Operand reads other than src1/src2/MAC accum (indexed op 4th slot) are counted if the op exists at this time.
8. The worklist cannot overflow (cap = vinfo_cap; each temp pushed once).
9. Multi-def temps (def_count > 1): only the last def is considered, and only if no use exists at all.

**Checked by.**
1. use_def.c: ssa_opt_scan_instr_uses (src1, src2, MLA accum, STORE dest lval), phi uses in ssa_opt_build_chains; loop rechecks use_count.
2. dest vreg must equal this temp; use_def.c: ssa_opt_vinfo_grow.
3. tcc_ir_instr_access_is_volatile; dest is already required to be a TEMP.
4. ssa_opt_has_side_effects + non-lval STORE / pure library helper exceptions.
5. ir_opt_helper_table_name (purity.c: ir_opt_sym_is_library_helper).
6. NOTHING in this function (orphan_params pass only runs in ssa_opt_dce at O>=1, not at -O0 or in dce_light).
7. dce_collect_src_ops handles src1, src2, and all MAC accums (`tcc_ir_op_is_mac`).
8. wl_count < cap and each temp is pushed at most once.
9. only the last def; no line for earlier defs (harmless: they stay).

**Tried.**
- a1.c atomics/strcpy/memcpy/asm with unused results: same.
- a2.c unused calls, struct/long long returns, indirect calls, volatile deref statements, dead arithmetic: same.
- a3.c setjmp/longjmp, isnan, casts, bswap/popcount, str* builtins unused: same.
- a4.c volatile bitfield/struct/long long/double reads as statements and comma exprs: same.
- a5.c, b2.c dead arithmetic/64-bit/float/MLA-shaped chains: same.
- b1.c all store forms through computed pointers (struct, bitfield, indexed, postinc): same.
- b3.c nested functions (static chain) with unused results; b4.c setjmp with volatile locals: same.
- c1.c-c3.c dead pure helper calls (isnan, soft-float, str*) followed by a call with args, looking for orphan FUNCPARAMVAL: same, but the killable-call path never ran - the calls are removed before this pass.

**Open.**
- Killable-call path never ran in any program, so condition 6 is unverified.
- Volatile reads cannot be observed in the judge (no side-effecting MMIO), so condition 3 was only exercised for crashes, not for removal.
- Weak: the function hardly reaches its interesting paths; no bug found.

## `dce_unreachable`

- hash: 08075b72fd
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03 (merged into dce.c 2026-12-17)
- kind: rewrites

**Says.** Walks the body's instructions from index 0 along JUMP/JUMPIF targets, every switch-table target and the fall-through, and NOPs each instruction the walk does not reach; returns how many it NOPed, and 0 for an empty body or one holding an IJUMP or an asm goto.

**Needs.**
1. Instruction 0 is where control enters the body, and `n` is the whole body.
2. Every successor of a reached instruction is reached: a JUMP's target, both edges of a JUMPIF, all targets and the default of a switch table, and i+1 for every op that falls through; RETURNVALUE, RETURNVOID and TRAP have none.
3. No reached instruction can leave for an index the walk does not name: no IJUMP, no asm goto, and no label whose address was taken that no IJUMP in this function names.
4. The five ops walked as terminators really never fall through, and every other op really does.
5. A call walked as a terminator really never returns.
6. The switch side table is current: the id is in range, `targets` is non-NULL for `num_entries`, and every target is still an instruction index.
7. NOPing an unreached instruction cannot break a reached one: nothing reached may name it, and no reached use may lose its def.
8. The bitmap and the worklist hold `n` instructions, each index is queued once, and marks outside [0, n) are dropped.

**Checked by.**
1. n == 0 check and initial mark at 0.
2. JUMP, JUMPIF, SWITCH_TABLE, RETURNVALUE/RETURNVOID/TRAP, default fall-through.
3. IJUMP scan, func_has_asm_goto check; a label whose address was taken and that no IJUMP here names: NOTHING.
4. source/ir/op_props.c:105-142: the ops with IROP_A_NO_FALLTHROUGH are JUMP, IJUMP, SWITCH_TABLE, RETURNVOID, RETURNVALUE, TRAP, LONGJMP, NL_LONGJMP, BUILTIN_RETURN. The last three are walked as fall-through, which only keeps more code.
5. through `tcc_ir_callee_is_noreturn` (source/opt/flat/dce/dce.c:24-37). **This does not hold**: see Tried.
6. tid bounds check. `targets` non-NULL: NOTHING (frame.c:377 and switch_head.c:161 test it). The target indices are kept current by compact_nops.c, sra.c, switch_head.c, if_convert.c, bool_diamond_branch.c, loop_relayout.c, branch_thread.c, regalloc_phi.c, regalloc_entry.c.
7. through `ssa_opt_nop_instr` (source/opt/ssa/engine/rewrite.c:22-53), which drops the instruction's use edges and leaves `def_instr`, `def_total` and every phi operand.
8. reach/wl allocations and `ir_opt_reach_mark` (source/opt/util/block_scan.c:240-247).

**Tried.**
- Condition 5 breaks. `out/b29_noinline.c`, `out/b2_asmabort.c`, `out/b14_quickexit.c`, `out/b1_asmexit.c`: a function of this translation unit whose symbol name (here through `__asm__("abort")`, `__asm__("quick_exit")`, `__asm__("exit")`) is one of the four names in the list, defined after its caller, and returning. Judged `o0`: b29 host `4\n3\n` rc 0, tcc -O0 `1\n1\n` rc 0; b14 host `4\n3\n`, tcc -O0 `3\n3\n`; b2 host `4\n3\n`, tcc -O0 `1\n1\n`; b1 host `4\n3\n` rc 0, tcc -O0 `3\n3\n` rc 1. The IR shows the whole tail after the call NOPed between `ssa_phi` and `ssa:rmw_byte_clear` (out/b2.dump), and `ssa_phi`'s CFG already lists that block with `preds: -`, because source/ir/cfg.c:52-58 trusts the same predicate. It is -O0 only: with `noinline` on the callee the tail still stands in the final IR at -O1, -O2 and -Os (out/b29_O1.dump, out/b29_O2.dump, out/b29_Os.dump); without it the callee is inlined at -O1 and up. Report: noreturn-name-match-static-defined-later.md (the judge says `o0`). Missing condition: the name list may only answer for a symbol that is not defined in this translation unit at all, not for one whose definition simply comes later. Likely fix: in dce.c:31-36 treat a callee whose Sym belongs to this TU (or whose ElfSym is not yet created) as defined, or ask `tcc_state->nb_...`/the sym's own definition flag instead of `elfsym()`. Fix complexity: S.
- `out/b6_exit_before.c` (same program, callee defined before the caller): output correct at every level, which pins the cause to the callee being still undefined when the caller is optimised.
- `out/b24_plainexit.c`: the same program with a plain `exit` and no asm label is `unclean` (UBSan: "execution reached an unreachable program point"), so the hosts drop that tail too; the asm-label form is what isolates tcc's own decision.
- Condition 3, the label-address part: `out/b11_labeladdr.c` is `rejected` (clang: "indirect goto in function with no address-of-label expressions") and `out/b18_labeladdr2.c` is `unclean` (ASan rc 1). A label address that leaves its function is not a program the hosts accept, so this is unproven both ways.
- Condition 6, `targets` non-NULL: no program; frontend/gen/stmt/switch.c:139-174 always allocates it and no pass clears it.
- Condition 7: `out/b16_vrpdead.c` (arms VRP proves dead, whose defs feed a phi at a join and a phi inside a loop), `out/b22_irreducible.c` (loop with a dead second entry), `out/b17_deadswitch.c`, `out/b19_stress.c`, `out/b21_deadvla.c`, `out/b23_deadstores.c` (dead arms holding a switch dispatch, a VLA, a struct copy, inline asm, stores through a pointer and to an array, a printf): all `same`.
- Condition 2: `out/b3_cov.c`, `out/b5_cov.c`, `out/b15_all.c`, `out/b19_stress.c`, `out/b20_switches.c` (two live tables, one with min_val != 0), `out/b28_final.c`: all `same`. `out/b25_asmgoto.c` and `out/b26_ijump.c` are `same` with the label blocks reachable only by the asm goto / the `goto *` still in place, so both bails hold.
- Coverage: `out/b28_final.c` and `out/b19_stress.c` run 51 of 54 lines; 26-28 run in b26, 30-31 in b25, 42-57 and 63-69 and 80-83 across b19/b20/b28. Only 23 never runs.

**Open.**
- Condition 5 is broken, see the report. The same wrong answer also reaches source/ir/cfg.c:52-58 and source/opt/flat/dce/dce.c:127, so at -O0 the CFG loses the edge too.
- Why the deletion stops at -O1 is not established: the tail survives there, so `tcc_ir_callee_is_noreturn` answers 0 at every -O1 point, but I did not find what makes `elfsym()` differ.
- Line 23 (`n == 0`) never ran, even for `void e0(void) { }` in `out/b27_empty.c`.
- `ir->func_has_asm_goto` is set in source/ir/gen/asm.c:58 and is not among the fields the per-function reset in source/ir/gen/state.c:111-114 clears (it clears `func_has_label_addr`); if the state is reused the flag outlives the function, which only makes the pass bail more.
- Not looked at: the other sub-passes of source/opt/ssa/dce/dce.c, and whether the flat sweep in source/opt/flat/dce/dce.c removes the same code at -O1 and up (it shares the helper).
- 2026-12-04 (Claude Opus 5.5): `noreturn-name-match-static-defined-later.md` closed: fixed by cece2109f6; its test bug_libc_name_own_function.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `dce_orphan_params`

- hash: 5a5978f51a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08 (merged into dce.c 2026-12-17)
- kind: rewrites

**Says.** NOPs every FUNCPARAMVAL/FUNCPARAMVOID whose call id belongs to no FUNCCALLVAL/FUNCCALLVOID left in the function, and returns how many it removed.

**Needs.**
1. Only FUNCCALLVAL/FUNCCALLVOID consume a FUNCPARAM; no other op binds arguments by call id.
2. A param and its call carry the same call id, read from the same operand slot with the same decoding.
3. Every live call is seen when has_call is filled (whole function, any distance or order from its params).
4. The bitmap holds every id that is indexed, and starts at zero.
5. A call missing from the IR is really never executed, or whoever removed it meant its arguments to go with it.
6. Dropping the param loses no side effect of its operand (volatile or faulting read).
7. Use lists stay consistent, so that the defs of the argument temps can die and live ones do not.
8. NOPing a quad that may be a jump target is harmless.
9. Ids shared by several calls (copied code, 16-bit wrap) never remove a live call's param.
10. Leaving an orphan behind (early return when max_cid is 0, i.e. only call id 0) is harmless.

**Checked by.**
1. NOTHING in this function. Read: the FUNCPARAM emitters listed by grep belong to calls (not each one opened).
2. `TCCIR_DECODE_CALL_ID((int32_t)tcc_ir_op_src2_imm(...))`; tccir.h: TCCIR_ENCODE_PARAM / TCCIR_ENCODE_CALL.
3. whole instruction scan (no block or window limit).
4. max_cid / nbytes allocation and bounds check.
5. NOTHING here; relies on the removers (dce_unreachable, ir_opt_nop_call_params users).
6. NOTHING.
7. rewrite.c: ssa_opt_nop_instr; dce.c: ssa_opt_dce rebuilds use lists when changes != 0.
8. rewrite.c: ssa_opt_nop_instr (the quad stays in place as NOP).
9. any call with the id keeps all its params.
10. NOTHING.

**Tried.** (none judged a hit; removal ran only in i.c, j.c, k.c, l.c)
- 1, 5: dead pure/library calls, strlen/memcpy/popcount, constant-false calls (a.c, c.c, f.c): same, nothing removed here.
- 5: noreturn die/trap/longjmp in a later argument, folded early (g.c, h.c, f.c): same, nothing removed here (also with TCC_DISABLE_PASS=dce).
- 5, 7: noreturn arm chosen by a constant only a later pass finds, so the earlier PARAMs are orphaned (i.c, j.c): same.
- 5, 7: same with struct, 64-bit and double arguments and temps shared with a later call (k.c): same.
- 5: same with longjmp and setjmp re-entry (l.c): same.
- 10: single dead call with id 0 (c.c `only`): same.

**Open.**
- 6: not attacked. A volatile read is not visible in output. On the unreachable-call path the argument order is unspecified, so dropping it is allowed there; for removed pure calls it is the remover's question (ir_opt_nop_call_params, dse.c), not reviewed.
- 1: the emitters of FUNCPARAMVAL were not each checked for a following call.
- 10: that the backend ignores a leftover orphan was not read in the code.

## `dce_ret_path_frame_store`

- hash: 6d07c19bcd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10 (merged into dce.c 2026-12-17)
- kind: rewrites

**Says.**  NOPs a STORE to a frame slot (a local, or a TEMP pointer that resolves to a stack location) when the straight-line code after it reaches a RETURN without a load, side effect, branch or impure read in between.

**Needs.**
1. The function has no static chain and no SET_CHAIN or INIT_CHAIN_SLOT (a nested function's "frame" store may be the parent's live frame).
2. The store really targets this function's frame: a local with vreg<0, or a TEMP pointer that resolves to a stack location, and not llocal.
3. Nothing between the store and the return reads the stored memory: no LOAD, LOAD_INDEXED, LOAD_POSTINC, BLOCK_COPY, SWITCH_LOAD, call, asm, and no lval source operand.
4. The return itself does not read the frame: RETURNVOID, or a RETURNVALUE whose source is a non-lval constant or TEMP.
5. Control cannot leave the straight line between the store and the return (no branch, and no join that matters).
6. The store is not volatile and does not touch a volatile variable.
7. A VAR or PARAM vreg read between the store and the return is not treated as pure (it shares storage with its home slot).
8. Memory that outlives the return is not removed (a store through a global pointer, an sret pointer, or the parent's frame).

**Checked by.**
1. has_static_chain and dce_has_chain_op.
2. frame_slot check; for the TEMP pointer case, ssa_opt_resolve_lea_stackloc.
3. ssa_opt_has_side_effects (rewrite.c:15), which excludes only MEM_READ, FLAGS_SET and FLAGS_READ; explicit LOAD/LOAD_INDEXED/LOAD_POSTINC/SELECT check; dce_collect_src_ops + dce_ret_op_is_pure_read catches lval sources and MAC accums.
4. dce_ret_op_is_pure_read on RETURNVALUE src1 (lval sources and VAR/PARAM vregs count as impure).
5. the BRANCH hazard is in ssa_opt_has_side_effects. Not tested by a program: the scan broke out only on calls and loads in my programs.
6. dce_instr_reads_volatile.
7. dce_ret_op_is_pure_read.
8. Only frame destinations are accepted, so stores through a global or sret pointer are skipped.

**Tried.**
- e1.c, e2.c, e3.c, g2.c: an escaped local array or struct, a store after esc(a), then a return of a constant, an expression or a call result. Stores were NOPed in e1, e3, g2, g1. All "same".
- f1.c: structs of 2, 3, 5 words, 2 chars and a double, plus long long and double locals, returned by value after the store. The NOP never fired there (the returns read memory), so the output stayed correct.
- g1.c: GNU nested functions that write the parent's local, called directly and through a pointer. The chain guard ran and the output was right.
- g1.c, e3.c: variable-index store, a loop of stores, a store with a volatile array, and a store through a volatile pointer. All "same".
- a1.c, a2.c, a3.c, b1.c, b2.c, b3.c: stores to unescaped locals. The SSA passes turned most of them into vregs before this pass saw a STORE, so the coverage is low.
- c1.c, c2.c (and b1.c, same function k shape): the judge gave verdict irexec for function k at O1, pass compact_nops_pre_slfwd, "writes address 0x80000001". It happens with ssa:dce:ret_store disabled too and before this pass runs. The compiled output was equal, so I did not report it.

**Open.**
- I did not find a miscompile; the 40-program budget was not used up (about 17 used).
- The RETURNVOID branch never ran. Every void function I wrote ended without an explicit RETURNVOID in the IR (the store was not removed there), so that branch is untested. The TEMP-pointer path ran in some programs but never fired a NOP.
- ssa_opt_resolve_lea_stackloc was not read: whether it can resolve a pointer to a stack location with a variable index was not checked beyond f3 in g1.c.
- A flags writer or a select between the store and the return was not exercised with the NOP firing.

## `dce_ret_op_is_pure_read`

- hash: 9c4422224c
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `1` iff operand `op` neither dereferences memory (`!op.is_lval`) nor reads a `VAR` or `PARAM` vreg (which share storage with frame slots).

**Needs.**
1. Any lvalue operand (`op.is_lval`) returns `0` so memory reads are never treated as pure.
2. Any `VAR` or `PARAM` vreg read (or `vr < -1` temp-local vreg, if tagged `VREG`) returns `0`.
3. Paired caller `dce_ret_path_frame_store` checks `dce_ret_op_is_pure_read` on every operand read by instructions between the candidate frame store and `RETURNVALUE`/`RETURNVOID`.

**Checked by.**
1. Returns `0` if `op.is_lval`.
2. Rejects `IROP_TAG_VREG` unless `vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP`.
3. `dce_ret_path_frame_store` checks `has_static_chain`, `dce_has_chain_op`, `LOAD*`, `SELECT`, `has_side_effects`, and `dce_collect_src_ops`.

**Tried.**
`t03`..`t39`: all `same`.

**Open.**  Nothing.
