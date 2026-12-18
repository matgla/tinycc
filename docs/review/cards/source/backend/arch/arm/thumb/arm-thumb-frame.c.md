# source/backend/arch/arm/thumb/arm-thumb-frame.c

## `tcc_gen_machine_prolog`

- hash: 23dd6d0077
- status: draft
- report: apply-args-lost-when-function-has-nested-function.md, apply-args-prologue-offset-over-4095-ice.md, apply-args-hard-float-vfp-args-not-saved.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: fact

**Says.**  Emits the function entry: PUSH of r0-r3 (variadic) and callee-saved/LR/FP, SUB SP, the frame pointer, the R9/chain/variadic/apply-args saves, and moves every incoming parameter to its allocated home.

**Needs.**
1. The register push list matches the allocator's dirty registers plus codegen's extra ones, and the total push + SUB SP keeps SP 8-aligned.
2. R7 is the frame base only if it is not also an allocated value.
3. While the prologue stores run, no scratch register is an incoming argument, R9 or the chain register.
4. The `__builtin_apply_args` block is saved exactly when the function uses it, with the offset of this function, and holds every argument register of the ABI in use.
5. Every immediate offset the prologue emits (apply stack pointer, stores, loads) is encodable or built in a register.
6. The parameter reg->reg moves are a true parallel move (chains, cycles, 64-bit pairs, the temp is not a destination).
7. VFP parameters (hard float) are read before any move writes d/s registers or the GPRs they unpack into.
8. Stack-passed parameters kept in registers are loaded after the parallel move; a captured parameter is copied whole into its frame home.
9. No per-function cache (imm_cache, mov_equiv) is valid at entry.
10. SP-relative offsets computed before a scratch PUSH still hold after it.

**Checked by.**
1. 383-411 (parity), 399-411 (ssp); the allocator's dirty set: codegen.c: tcc_ir_codegen_generate.
2. 342-344 (ICE on mismatch).
3. 512-516 mask passed to every `_ex` store, 659-670 incoming mask; 702, 736-739 scratch with mask.
4. NOTHING at 580: the flag and offset are read from tcc_state after the nested functions were compiled, which clears them (function.c:978-979; regalloc.c finalize_nested_functions restores only the FP/LR flags): apply-args-lost-when-function-has-nested-function.md. NOTHING at 577-595 for VFP argument registers under hard float: apply-args-hard-float-vfp-args-not-saved.md.
5. NOTHING at 587 (apply-args-prologue-offset-over-4095-ice.md); stores 1194-1203 and loads 170-192 do fall back to a register.
6. 836-936 by reading (acyclic first, then cycle rotation through IP or a free r4-r11, ICE if none); the cycle part never ran.
7. Known bug hardfloat-prolog-double-param-clobbered.md (lines 799-815 move float params before the double unpack).
8. Lines 945-946 load last; known bug nested-captured-stack-composite-param-partly-copied.md (703-709 copy only 8 bytes).
9. NOTHING at line 319/313: `imm_cache` is not reset here (known bug imm-cache-survives-function-end-after-tail-call.md).
10. NOTHING found (carried over from the first card: offsets computed before a scratch push at ~702/736).

**Tried.**
- aa_twice.c, bb_r3ret.c, cc_cycle.c, dd_cycle.c, cc_nested.c, cc_straddle.c, dd_dead.c: ordinary, chain and nested prologues, same (117-148 of 268 lines). cc_cycle.c / dd_cycle.c did not reach the cycle rotation (866-934 never ran).
- bb_far.c, cc_ssp.c: far frame / stack protector, same (150-158 lines).
- bb_hfstack.c, dd_hfspill.c (hard float): same (166-171 lines).
- aa_nested.c, aa_nested2.c: apply_args with a nested function: o0, apply-args-lost-when-function-has-nested-function.md.
- aa_big.c: apply_args with a 4 KiB frame: error (ICE), apply-args-prologue-offset-over-4095-ice.md.
- bb_hfapply.c: apply_args under hard float with float parameters: o0 (`972` for `304`), apply-args-hard-float-vfp-args-not-saved.md.

**Open.**
- Never ran in any judged program: the parallel-move cycle rotation (866-869, 884-934), the R9 slot and incoming-mask paths of `text_and_data_separation` (514, 534, 539) and the rodata anchor (957), VFP s->s / s->gpr parameter moves (809, 813), the odd stack-size round-up (448), extra_prologue_regs LR/R9 skips (326, 352, 369-371).
- Carried over from the first card: `__builtin_apply_args` in a function with `push_arg_regs` but not `func_var` (split struct parameter): `offset_to_args` (425) adds the r0-r3 push only for `func_var`, so the stored stack-args pointer may point at the pushed r0; not judged (clang has no `__builtin_apply_args`).
- Need 10 (scratch PUSH shifting SP-relative offsets) has no program.

## `tcc_gen_machine_calls_reload_r9`

- hash: 2fe21e04df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if some call in the function (indirect, __builtin_apply, or direct to a callee not in this module and not noreturn) reloads R9 from slot 0, so the prologue must store R9 there.

**Needs.**  1. Every call site whose codegen reloads R9 (restore_r9 in arm-thumb-call.c:3222) makes this return 1.
2. The scan sees the same callee operand as the call site (same machine_op_from_ir result).
3. No other path reads the slot (fp_mop_do_bl pushes/pops R9 itself).

**Checked by.**  1. line 154-161 uses the same predicate pair as arm-thumb-call.c:3222; indirect calls give a non-SYMBOL operand, so in_this_module is 0 and the result is 1.
2. line 158-159 build the operand the same way as the call site; the symbol state cannot change between prologue and call codegen of one function.
3. arm-thumb-fp.c:212 saves R9 on the stack around soft-float BLs, not via slot 0.

**Tried.**  p2.c (-mpic-data-is-text-relative, indirect call, direct local calls, vararg): same, 11 of 12 lines ran.

**Open.**  Calls emitted by ops other than FUNCCALL* (helper libcalls, memcpy, tail calls) were not checked for slot reads.

## `prologue_load_stack_param`

- hash: d71115b898
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads the stack-passed parameter at offset off into lo (and hi for 64-bit) in the prologue, building a large offset in the destination register itself.

**Needs.**  1. adj is the right frame offset of the parameter (param_frame_offset).
2. For hi>=0 and a large offset, lo is not also base and not a register holding a live parameter loaded later; ldr hi must precede ldr lo.
3. adj+4<=4095 test is the right bound for the 64-bit immediate form.
4. Base is SP or FP consistently with where the frame is at this point.

**Checked by.**  1. param_frame_offset (not in group).
2. lines 191-192 load hi first, then lo from [lo]; lo was a scratch or an allocator register not a source.
3. line 183 (checked against the 2-word LDRD-less load_from_base only).
4. line 172 picks base from need_frame_pointer.

**Tried.**  p5.c (9000-byte frame, 64-bit and 32-bit stack params in a loop): same, large-offset int64 path ran (188, 190-192; 189 did not: the offset fit a MOV). p1.c too. p4.c did not reach the function.

**Open.**  Lines 177-179, 185-186 and 189 never ran; the case that lo equals base is not examined.

## `tcc_gen_machine_prolog_saved_lr`

- hash: 57ecbdafbe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the static flag set by the last prologue: LR was saved and is free.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  n/a.

**Open.**  nothing.

## `tcc_gen_machine_outline_window_open`

- hash: b600a19c01
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the frame_word pairing state at the start of an outliner window.

**Needs.**  1. No other cache (imm_cache, spill cache) carries across the window edge.

**Checked by.**  1. NOTHING in this function; the other caches are reset elsewhere (thumb-outline.c).

**Tried.**  p7.c (-Os outliner: four LR-saving functions sharing a block, 2 bodies and 6 calls): same, 3 of 3 lines. p6.c did not reach it (its functions save no LR).

**Open.**  Other ot() caches at window open not examined.

## `tcc_gen_machine_outline_window_closed`

- hash: 6724d79b0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Undoes the window's code size, clears frame_word and the spill cache kind after the window is replaced by BL.

**Needs.**  1. All caches that saw the window's instructions are invalid afterwards (imm_cache, frame_word, spill cache).
2. bytes equals what ot() counted.

**Checked by.**  1. lines 214, 217 clear two; imm_cache is not touched here: NOTHING in this function.
2. thumb-outline.c caller.

**Tried.**  p7.c: same, 6 of 6 lines. p6.c did not reach it.

**Open.**  imm_cache validity after the window.

## `tcc_gen_machine_outline_emit_bl`

- hash: baaacdbba0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits a BL with an R_ARM_THM_JUMP24 reloc to a shared body, flushing the literal pool first if needed.

**Needs.**  1. ind is at the window start; 2. pool flush does not land between the check and BL; 3. code_size counts 4 bytes.

**Checked by.**  1. thumb-outline.c:1064; 2. line 226-227 flush before pos = ind; 3. line 225.

**Tried.**  p7.c: same, 9 of 10 lines (227 not: no pool flush). Not reached by p6.c.

**Open.**  R9/call-site markers are not added for the outlined BL; not examined.

## `tcc_gen_machine_outline_emit_raw`

- hash: 73a8da68df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits one halfword with o().

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  p7.c outlines 6 windows with 0 fallbacks, so it did not run there. Rework 2026-12-10: out/r1.c (tests/ir_tests/bug_overflow_builtins_mixed_operand_types.c with the _p builtins spelled through a temporary; at -Os TCC_OUTLINE_STATS=1 reports 43 bodies, 61 calls, 12 fallbacks) ran 3 of 3 lines through the fallback at thumb-outline.c:1083-1084 (judge: same at every level).

**Open.**  nothing for this function. Aside: r1.c reports "saved -42 bytes", the fallbacks make -Os code larger than without the outliner (size, not correctness).

## `ssp_sym`

- hash: 9a6e72b0fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the external symbol for a stack-protector name.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  n/a.

**Open.**  nothing.

## `ssp_load_guard`

- hash: e51a0c3363
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads the value of __stack_chk_guard into reg through the literal pool.

**Needs.**  1. reg is not live.

**Checked by.**  1. callers: ssp_prologue excludes live regs, ssp_epilogue uses IP.

**Tried.**  p1.c, p3.c (-fstack-protector-all): same.

**Open.**  nothing.

## `ssp_prologue`

- hash: 57b4b26797
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the guard at ssp_canary_off(SP) using IP, preserving incoming args, R9, static chain.

**Needs.**  1. Registers live on entry are not clobbered, incl. scratch for a large offset.
2. IP is free here.

**Checked by.**  1. line 271 live mask passed to store_to_sp_ex.
2. IP is not an argument register.

**Tried.**  p1.c, p3.c with 5000-byte frames: same.

**Open.**  nothing.

## `ssp_epilogue`

- hash: cc388d86d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares the canary with the guard and calls __stack_chk_fail on mismatch.

**Needs.**  1. SP is the frame bottom.
2. r3, IP free, return value not in them.
3. Large offset (>=4096) works.
4. No pool lands between B and BL.

**Checked by.**  1. tcc_gen_machine_epilog restores SP first (line 981-985).
2. comment; return in r0/r1/VFP.
3. lines 281-287.
4. line 289.

**Tried.**  p1.c, p3.c (large frames, vararg, alloca, double return): same, 17 of 17 lines.

**Open.**  Return value in r3 (e.g. a 128-bit/struct return) not examined.

## `epilogue_return_over_pushed_args`

- hash: e6e1712241
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops the saved registers except LR, then LDR PC,[SP],#(4+vararg_push_size).

**Needs.**  1. LR is the lowest word above the popped registers.
2. 4+vararg_push_size fits the post-index imm12.

**Checked by.**  1. caller guarantees lr_saved. 2. NOTHING (vararg_push_size is at most 16 on ARM).

**Tried.**  p2.c, p3.c: same.

**Open.**  nothing.

## `tcc_gen_machine_epilog`

- hash: 4852f8f72b
- status: draft
- report: imm-cache-survives-function-end-after-tail-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the function epilogue and resets per-function state.

**Needs.**  1. SP restored from FP when it may have moved.
2. SSP check before dealloc.
3. Return form matches how registers were pushed (vararg, LR).
4. State (ssp_canary_off, rodata_anchor_reg, imm_cache) reset for the next function.

**Checked by.**  1. lines 981-985.
2. 986-987.
3. 990-1019.
4. 1021-1027: imm_cache is NOT reset here (open report imm-cache-survives-function-end-after-tail-call.md).

**Tried.**  p1-p7: same; every line ran in some program (997-1003, vararg without LR, in p1; 983-984, 993, 1013-1018 in p3).

**Open.**  nothing.

## `tcc_gen_machine_finish_noreturn`

- hash: 7f7a55e106
- status: draft
- report: imm-cache-survives-function-end-after-tail-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finishes a function that ends in a noreturn call: resets state and flushes the pool.

**Needs.**  1. Same state resets as epilog.

**Checked by.**  1. lines 1032-1036; imm_cache not reset, same open report.

**Tried.**  p6.c (noreturn die): same.

**Open.**  nothing.

## `tcc_gen_machine_number_of_registers`

- hash: a90101642e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 11.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  n/a.

**Open.**  nothing.

## `tcc_gen_machine_store_to_stack`

- hash: 8894269d1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: FP-relative store with no extra scratch exclusions.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  nothing: no program can run it. Verification (2026-12-10): it has no caller in the compiler (grep of source/: only its definition and the tcc.h prototype; only the unit test tests/unit/arm/armv8m/test_gen_dispatch_smoke.c:910 calls it), so no C program reaches it; every real store goes through tcc_gen_machine_store_to_stack_ex.

**Open.**  Dead code: delete it or keep it for the unit test; no program can cover it.

## `tcc_gen_machine_store_to_stack_ex`

- hash: 1ce21b1cf8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits STR reg,[FP/SP,#+-off], or when the offset does not encode, materialises it in a scratch register and emits STR reg,[FP/SP,rr].

**Needs.**
1. The scratch register differs from reg, FP/SP and every register live at the call.
2. Large offsets are fully materialised with the right sign (th_offset_to_reg_ex).
3. The store elided or rewound by store_word_to_base is really redundant (redundancy cache / pair rewind sound).
4. FP/SP is FP only when a frame pointer exists, else SP.

**Checked by.**
1. line 1194: exclude mask (1<<reg)|(1<<base)|extra_exclude; callers pass the live prologue registers (arm-thumb-frame.c: prologue, ssp_prologue).
2. th_offset_to_reg_ex (arm-thumb-emit.c), sign passed through.
3. arm-thumb-emit.c: store_word_to_base - not reviewed here.
4. line 1183 (need_frame_pointer).

**Tried.**  a1.c (variadic prologue with 5000-byte frame, many constant stack args), a3.c (-fstack-protector-all + big frame + variadic): all "same", all lines ran.

**Open.**  Soundness of the store-elision caches in store_word_to_base for prologue stores; whether prologue_incoming_mask covers every live register on every prologue path.

## `tcc_gen_machine_store_to_sp`

- hash: a6e4029f1b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: SP-relative store with no extra scratch exclusions.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  nothing: no program can run it. Verification (2026-12-10): it has no caller in the compiler (grep of source/: only its definition and the tcc.h prototype; nothing calls it, not even a unit test), so no C program reaches it; every real store goes through tcc_gen_machine_store_to_sp_ex.

**Open.**  Dead code: delete it or keep it for the unit test; no program can cover it.

## `tcc_gen_machine_store_to_sp_ex`

- hash: 4916cf020b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits STR reg,[SP,#+-off], or when the offset does not encode, materialises it in a scratch register and emits STR reg,[SP,rr].

**Needs.**
1. The scratch register differs from reg, SP and every register live at the call.
2. Large offsets are fully materialised with the right sign (th_offset_to_reg_ex).
3. The store elided or rewound by store_word_to_base is really redundant (redundancy cache / pair rewind sound).
4. SP is SP.

**Checked by.**
1. line 1219: exclude mask (1<<reg)|(1<<base)|extra_exclude; callers pass the live prologue registers (arm-thumb-frame.c: prologue, ssp_prologue).
2. th_offset_to_reg_ex (arm-thumb-emit.c), sign passed through.
3. arm-thumb-emit.c: store_word_to_base - not reviewed here.
4. fixed to R_SP, line 1217.

**Tried.**  a1.c (variadic prologue with 5000-byte frame, many constant stack args), a3.c (-fstack-protector-all + big frame + variadic): all "same", all lines ran.

**Open.**  Soundness of the store-elision caches in store_word_to_base for prologue stores; whether prologue_incoming_mask covers every live register on every prologue path.

## `load_immediate`

- hash: b1526c37b8
- status: draft
- report: imm-cache-survives-function-end-after-tail-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Puts a 32-bit constant or symbol address in reg, skipping the emit when imm_cache says reg already holds it, or copying from another register holding it.

**Needs.**
1. imm_cache[reg] is valid only if reg really holds that value on every path reaching here (not across function start, labels, calls, IT blocks).
2. A mov-copy from a holding register is only used when that register still holds the value.
3. The cache entry recorded after the emit matches what the emitted code leaves in reg.
4. Symbol loads never use or set the cache.

**Checked by.**
1. NOTHING in this function: relies on ot() decode invalidation and resets at IR boundaries/calls; function start is not reset (open report).
2. load_constant_from_holding_reg checks valid, sym==NULL, value (arm-thumb-emit.c 2424).
3. lines 1384-1389, after the emit.
4. line 1351.

**Tried.**  a1.c, a2.c, a3.c (stack-arg constants, repeated and distinct, large struct arg, ssp prologue): "same".

**Open.**  Cache validity across branch targets and IT blocks not probed; cross-function survival is the open report.

## `gcall_or_jump_mop`

- hash: 72c49ac421
- status: draft
- report: call-constant-address-emitted-pc-relative.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits a call (BL/BLX) or, when tail_call_pending, a jump (B.W/BX) to a symbol, a constant, or a value in a register or slot; adds R_ARM_THM_JUMP24 (and a local-call marker) for symbols.

**Needs.**
1. A symbol target branches to that symbol (reloc on the right sym, correct B vs BL, helper swap keeps the callee's contract).
2. A constant (MACH_OP_IMM) target branches to that absolute address.
3. An indirect target register is not R0-R3 and survives until the branch (scratch not clobbering args).
4. A tail jump through a register uses a register that the epilogue already popped past (not r4-r11 restored, not SP-relative slot).
5. needs_deref is cleared only when the register already holds the function value.
6. The symbol addend is carried to the relocation.

**Checked by.**
1. 1247-1286 (reloc greloc on reloc_sym; is_jmp picks b_t4/bl_t1)
2. NOTHING
3. 1317-1335 (arg_regs excluded; scratch_global_exclude)
4. arm-thumb-call.c: thumb_call_mop (moves r4-r11 target to R_IP before the pop); the SPILL/other kinds here are not guarded
5. 1313-1314 (btype FUNC test; never ran)
6. NOTHING (a reloc_sym call drops `addend`: greloc has addend 0; no caller sets one)

**Tried.**
2. `((fn)0x20000100)(x)` and `((fn)0x100)(x)`: ICE "invalid opcode", resp. pc-relative bl (out/t8.c, t9.c, t10.c): new bug call-constant-address-emitted-pc-relative.md.
4. Tail calls through params (reg and stack-passed), struct fields, arrays, globals, derefs, 64-bit args (out/t1, t2, t5, t6, t7): same.
6. Nothing tried; no source construct yields a sym+addend call.

**Open.**  The memcpy/memset/memcmp helper swap (1247-1249) and the R_ARM_YASOS_LOCAL_CALL marker (1286) did not run: the judge builds with -fno-pic, which turns text_and_data_separation off, and `-fpic` did not enable it (out/t3.c, t4.c). Line 1314 never ran. Tail-call with a SPILL target not reached.

## `tcc_gen_machine_return_value_mop`

- hash: 2ac11fed14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Moves the returned value into the AAPCS return registers: s0 or d0 on hard float, R0:R1 for 64-bit values, R0 for everything else.

**Needs.**
1. Hard-float float32: s0 receives the value, whether it sits in a VFP reg, a GPR, or memory or an immediate.
2. Hard-float double (not complex): lo and hi are both in GPRs before the VMOV, and the second `mach_ensure_in_reg` call excludes the first one's register.
3. Soft-float 64-bit: lo goes to R0 and hi to R1 without one overwriting the other's source. Line 92 says the source hi is never in R0.
4. 32-bit, already in R0: no code is emitted. This is valid only if R0 holds the value itself, not an address (`needs_deref` is clear).
5. IMM: R0 gets the full 32-bit value.
6. SYMBOL: R0 gets the address plus addend, or the loaded value with the right width and signedness when `needs_deref` is set.
7. Any other kind: the value reaches R0 and the scratch registers are restored.
8. Hard float and 64-bit non-double, non-complex types, e.g. `_Complex float`, go to the right registers.
9. No IT block is open, or the MOV elision is safe.

**Checked by.**
1. 57-70 (a1.c, b1.c ran 57-70; line 61-62 ran in b1.c)
2. 76-88: `excl` bit at line 85. Ran in a1.c, b1.c and c2.c.
3. NOTHING. The AAPCS comment at lines 92-93 is a claim, and the pair-allocation guarantee is not in this function. The code at 98-105 ran in a1.c, a2.c, b1.c and b2.c (64-bit integer returns, hard and soft float; fsec/r1.verdicts).
4. 109 (`needs_deref` tested).
5. 113-116 (ran).
6. 123-126 (address + addend, ran in b1.c and b2.c). The `needs_deref` branch 129-132 never ran in any program: NOTHING for the loaded-value width/signedness.
7. 138-142 (ran in b1.c and b2.c).
8. 76-77: `!src.is_complex` is tested. A complex double goes to the 64-bit path and R0:R1, but hard-float AAPCS uses d0/d1. c2.c `_Complex float`/`_Complex double`/struct returns came out right, so the caller lowers them.
9. NOTHING in this function. `ot_check_mov_reg` at line 141 checks `pool_flush_it_pending`.

**Tried.**
- a1.c, a2.c: float, double, long long, `_Complex`, struct returns from pointer, global, argument and computed sources (hard and soft float). Same.
- b1.c, b2.c: pointer, function-pointer, stack-passed argument (int, float, double, long long), table, constant and conversion returns (hard and soft float). Same.
- c1.c, c2.c: volatile and struct-field global loads, hard-float `_Complex` and homogeneous aggregate returns. c1.c judged "missed" (10 of 50 lines ran); c2.c same.

**Open.**
- Only lines 129-132 (SYMBOL with `needs_deref`) never ran in the 6 programs (verifier, from fsec/r1.verdicts: b1.c ran 46 of 50 lines); condition 6's deref half has no evidence.
- Register-pair allocation for condition 3 was not attacked with high register pressure.
- Condition 9 was not tried.
- Hard-float `_Complex double` with `src.is_complex` and a non-lowered caller was not found.

## `tcc_gen_machine_lea_mop`

- hash: 163976611f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes the effective address of `src` (`PARAM_STACK`, `CHAIN_REL`, `FRAME_ADDR`, `SYMBOL`, or fallback) into `dest`.

**Needs.**
1. Direct `dest_reg` optimization only triggers when `dest` is a non-deref `REG` and does not collide with `CHAIN_REL` `base`.
2. `CHAIN_REL` handles `off == 0`, small `add`/`sub` immediates, and large offsets without clobbering `r` or `base`, and restores `chain_scratch`.
3. `dest` is never `MACH_OP_REG` with `needs_deref` (else `excl = 0` at lines 1086/1137/1145 could clobber `dest`'s base register before `mach_writeback_dest`).
4. `src` is never `MACH_OP_SYMBOL` or `REG` with `needs_deref == true` (else `mach_ensure_in_reg` dereferences instead of returning the address).

**Checked by.**
1. `arm-thumb-frame.c:1077-1079, 1098-1101`.
2. `arm-thumb-frame.c:1093-1133`.
3. NOTHING in `tcc_gen_machine_lea_mop` (relies on `TCCIR_OP_LEA` dest never being an lvalue).
4. NOTHING in `tcc_gen_machine_lea_mop` (relies on `TCCIR_OP_LEA` src1 never having `is_lval == 1`).

**Tried.**  `out/nested_tramp_chain.c` (35/53 lines), `out/lea_writeback_pld.c`, `out/writeback_kinds.c` (`same`).

**Open.**  `CHAIN_REL` `off == 0` (1106) and `SYMBOL` `!needs_deref` when `dest` is spilled or non-reg (`1145-1152`) were not hit at `-O2`.
