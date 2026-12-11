# source/opt/flat/dce/dead_vla.c

## `tcc_ir_opt_alloca_load_fwd`

- hash: d6f1663dcf
- status: draft
- report: alloca-load-fwd-computed-goto-entry.md, alloca-load-fwd-nop-jump-target.md
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.** For every `VLA_SP_SAVE` whose destination is a direct frame slot, when the next instruction that is not
a NOP is a `LOAD` of that slot into a plain vreg and no other instruction of the function names the slot, it
retargets the `VLA_SP_SAVE` at that vreg and NOPs the `LOAD`; it returns the number of pairs folded.

**Needs.**

1. Instruction i is a `VLA_SP_SAVE` that writes a memory slot of this frame, so that its value is the saved stack top.
2. Instruction j is a `LOAD`, and nothing but NOPs lies between i and j, so the value at j is the value written at i.
3. No control flow enters between i and j: no jump targets j or any instruction in (i, j].
4. The `LOAD` reads the whole 4-byte value the `VLA_SP_SAVE` wrote: the same slot, 32 bits wide, no register pair, no sub-word extension.
5. The `LOAD`'s destination is a plain vreg value, so that defining it at i is a definition and not a write through a pointer or to a slot.
6. No other instruction of this function reads the slot (it would find it unwritten after the rewrite) or writes it (the `LOAD` would have read the other value).
7. No code outside this function reads or writes the slot: a nested function through the static chain, inline asm naming the frame offset.
8. The vreg the `VLA_SP_SAVE` now defines is not read before i on any path that reaches the pair.

**Checked by.**

1. 472-478 (`op`, tag, `irop_is_local`, `irop_get_vreg == -1`); `is_param` is not tested, see Open.
2. 481-489; the NOP skip at 482-483 is what condition 3 needs and does not test.
3. NOTHING for two cases, both reported: 490 tests only `ld->is_jump_target`, which a label reached only by `goto *p` never carries (`ir/gen/jump.c:44-46` marks JUMP/JUMPIF targets only), and 482-483 skips NOPs without testing their `is_jump_target`. `asm goto` labels are marked (`ir/gen/asm.c:81`, `tcc_ir_asm_mark_targets`).
4. 496-500 (same slot), 502 (`irop_needs_pair`), 504 (destination btype); the source operand's btype is not tested, NOTHING, see Open.
5. 508-512.
6. 515-554, for operands that name the slot directly in dest, src1 or src2. NOTHING for a read or write through a pointer to the slot, for an access at an overlapping offset, and for an operand in the third operand slot or in MLA's accumulator, see Open.
7. NOTHING; the pass has no `captured_count` / `has_static_chain` / `nb_nested_funcs` / `IR_FN_INLINE_ASM` bail, which `tcc_ir_opt_dead_vla_struct_elim` has at dead_vla.c:380-386.
8. follows from 2.

**Tried.**

- out/p06_ijump_on_load.c: hit, want 2, -O1/-O2/-Os give 101; a label only `goto *p` reaches sits between the SP_SAVE and the LOAD (report alloca-load-fwd-computed-goto-entry.md).
- out/p07_nop_jump_target.c: hit, want 2, -O1/-O2/-Os give 101; a plain `goto` whose target instruction dead_vla_struct's orphan sweep NOPed (report alloca-load-fwd-nop-jump-target.md).
- out/p06_ijump_on_load.c with TCC_DISABLE_PASS=alloca_load_fwd: no difference and 0 of 70 lines ran, so the fault is this pass.
- out/p11_asm_goto.c: same; the same shape with `asm goto` instead of `goto *p`, whose label is marked, so the pass bails (control for p06).
- out/p12_two_reads.c and out/p13_restore_reads.c: same; a second direct reader of the slot (a second LOAD, a `VLA_SP_RESTORE` of an inner VLA scope) makes 515-554 refuse the rewrite.
- out/p01_basic.c, out/p08_param_dest.c, out/p09_many_params.c, out/p10_asm.c: same, 50 of 70 lines ran; the rewrite fires for an alloca, for an alloca assigned to a parameter, with six parameters, and next to an inline asm block, and the result is right.
- out/p05_nested_noinline.c: the dump shows the rewrite firing while a nested function reads the slot through the static chain; the hosts reject nested functions, so there is no judged verdict.
- out/p02_ijump_mid.c, out/p03_nested.c, out/p04_ijump_label.c: did not reach the pair; a label in a scope that owns a VLA gets a `VLA_SP_RESTORE` in front of it, and the nested function was inlined into the parent, which gave the slot a second direct reader.

**Open.**

- Line 504 tests the btype of the `LOAD`'s destination, not of its source; no way was found to have the capture slot read narrower than a word, so the gap is argued, not tested.
- The scan at 515-554 reads dest, src1 and src2 only: the third operand slot (SELECT, FMA/FMS, LOAD_INDEXED, STORE_INDEXED) and MLA's accumulator are not read, and an access at an overlapping offset is not seen. The group runs in phase 4 before SSA, where those ops are not yet made, but `run_dead_store_and_cleanup` runs `late_cleanup` again up to four times in the `gens_call_result` loop. Overlapping offsets cannot matter while j is adjacent to i, which the pass requires.
- `is_param` is tested on neither operand; in the dumps the capture slots are negative offsets and stack parameters positive, so no collision was seen, which is not a proof.
- `tests/unit/arm/armv8m/test_opt_dead_vla.c` was not read.

## `analyze_dead_vla`

- hash: 4b37d2d88f
- status: draft
- report: dead-vla-struct-int-from-vla-addr-store.md, dead-vla-struct-store-index-undefined.md, dead-vla-struct-conditional-store-temp.md
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: fact

**Says.** Returns 1 when the VLA allocated at `vla_idx` is never observed, with the SP_SAVE index and the instructions (address arithmetic and stores into it) that the caller turns into NOPs.

**Needs.**
1. The SP_SAVE after the VLA_ALLOC captures this VLA's base into a local slot.
2. Nothing else writes that slot.
3. Every read of the slot, on every path, is seen.
4. Every definition of a tainted TEMP yields an address inside this VLA.
5. A tainted value is a pointer into the VLA, not merely an integer computed from it.
6. The address does not leave through a non-TEMP, a call, a return, a compare or an unmodelled op.
7. No load through a tainted address.
8. A store with a tainted value is not removed or left dangling.
9. A store with a tainted index is not left with its index deleted.
10. Every instruction that writes through a tainted TEMP (STORE forms, a deref dest of another op, a BLOCK_COPY pointer) is killed or blocks the elimination.
11. A killed store has no other effect (volatile read in its source, volatile VLA).
12. No hidden user of the address: nested function, asm, computed goto, setjmp.

**Checked by.**
1. 87-102 (adjacency is the frontend's promise, comment at 85).
2. 106-122 (only lval StackOff dests).
3. NOTHING: the scan starts at save_idx + 1 (124) and relies on linear order following scope.
4. NOTHING (report: dead-vla-temp-with-second-def.md).
5. NOTHING (report: dead-vla-integer-from-address-taints-other-object.md).
6. 221-229.
7. 180-188.
8. 202-208.
9. NOTHING (report: dead-vla-store-index-tainted.md).
10. 194-214 for the STORE forms only; NOTHING for a deref dest of another op or BLOCK_COPY.
11. NOTHING.
12. `dead_vla.c: tcc_ir_opt_dead_vla_struct_elim` (captured_count, static chain, nested funcs, IJUMP/SETJMP/LONGJMP/ASM bail).

**Tried.**
- 3: t4.c, gotos placing the reads before the writes inside the VLA scope: same.
- 3: v2.c, two VLAs in a loop body: same.
- 10: t3.c (struct, double elements), u3.c and v1.c (call result, division, float, 64-bit, complex, bool, bswap): same; no deref dest from a non-STORE op was observed to matter.
- 11: not run; the judge cannot observe a lost volatile read.

**Open.** BLOCK_COPY operand layout and which earlier passes can give a non-STORE op a deref dest were not read. Lines 135, 163-165, 169-172 (RESTORE of the slot, tainted src2 via a non-store, MLA) and 205-207 were not seen to run. t1.c and t7.c in out/ are the known sl-forward-lea-map-temp-defined-twice.md, not this function.

## `sweep_orphan_tmp_defs`

- hash: e349c316c6
- status: draft
- report: dead-vla-orphan-sweep-drops-volatile-load.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  NOPs, to a fixpoint and over the whole function, every whitelisted pure-looking op whose TEMP result has no counted use.

**Needs.**
1. Every src1/src2 read of a TEMP is counted, deref reads included.
2. The MLA accumulator is counted.
3. Fourth-operand reads of other ops (UMAAL, SMLA*, FMA, FMS, FNMS) are counted.
4. The address in a STORE, STORE_INDEXED or STORE_POSTINC dest is counted.
5. Any other op that reads its dest as an address (BLOCK_COPY, a non-STORE op with a deref TEMP dest) is counted.
6. A removed op writes no memory.
7. A removed op performs no volatile read through its operands.
8. A removed op sets no flags or other state that a later op reads.
9. No TEMP is read outside the IR operands (inline asm).
10. use_count is never indexed past max_tmp.

**Checked by.**
1. 281-300
2. 302-312
3. NOTHING (UMAAL is created in opt/ra, which runs later; no direct `->op =` for SMLA*/FMA was found)
4. 325-339
5. NOTHING (BLOCK_COPY dest is a stack offset at both creators: str_strcpy.c, block_copy_init.c)
6. 351
7. NOTHING. FALSE: shown below. 347 filters by opcode only; ASSIGN/ADD/AND/... with a deref source is a load.
8. 244-256 (no carry-generating or compare op in the list)
9. dead_vla.c: tcc_ir_opt_dead_vla_struct_elim (bails on IR_FN_INLINE_ASM)
10. 287, 297, 309, 335, 357

**Tried.**
- 3: nothing run.
- 5: out/a.c (struct stores through computed pointers, indexed and post-increment stores) same; out/b.c (bitfields, struct return, 64-bit) same.
- 7: out/v.c, judged same (the judge cannot see a volatile read). Disassembly shows the defect.

**Open.**
- CONFIRMED BY DISASSEMBLY, filed at verification as dead-vla-orphan-sweep-drops-volatile-load.md (judge cannot see it, `same`): in out/v.c, `*p + 1;` and `reg & 4;`
  (volatile) next to a dead `int vla[n]`. -O0 does both loads; -O1 emits only `bx lr` for f. With
  TCC_DISABLE_PASS=dead_vla_struct the -O1 code loads both again, and the IR after the pass has both ops NOPed.
  Without the VLA (out/v_novla.c) -O1 keeps both. Missing condition: a removed op must have no volatile lval operand.
  Likely fix (S): at 347-360 skip q when src1 or src2 is lval and tcc_ir_access_is_volatile.
  Compile by hand with: armv8m-tcc -std=gnu11 -O1 -fno-pic -mno-sb-relative-got -I/usr/arm-none-eabi/include -c.
- Lines 308-310 (MLA accumulator is a TEMP) and 358 never ran.
- analyze_dead_vla and the rest of the caller were not reviewed.

## `tcc_ir_opt_dead_vla_struct_elim`

- hash: 8d0d300b05
- status: draft
- report: dead-vla-orphan-sweep-drops-volatile-load.md, dead-vla-struct-conditional-store-temp.md, dead-vla-struct-int-from-vla-addr-store.md, dead-vla-struct-store-index-undefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  NOPs a VLA_ALLOC, its SP_SAVE, and the address arithmetic and stores that only reach the VLA, when nothing reads the VLA or lets its address escape; then sweeps orphaned temp defs and drops the forced frame pointer.

**Needs.**
1. No other function sees the VLA (static chain, nested funcs, captures).
2. No control-flow or memory op the pass does not model (computed goto, setjmp/longjmp, inline asm) can reach the VLA.
3. The VLA's only address source is the SP_SAVE slot, written once.
4. Every read of that slot, and of any temp derived from it, is either a pure address propagator into a temp or a store base.
5. No value read from the VLA (deref of a tainted temp) is used, for every operand position including MLA accum and STORE value.
6. A tainted temp is only ever the VLA address plus an offset on every definition (not ?:, not an integer mixed with another address).
7. Every op that uses a tainted temp as store base is killed; every use of a killed def is also killed (STORE_INDEXED index, volatile operands).
8. The sweep NOPs only defs that are truly unused and side-effect free (stores' base counted as uses, volatile loads kept).
9. Frame pointer is dropped only when no other reason for it (VLA, apply_args, static chain, frame_address) remains.

**Checked by.**
1. 380
2. 384-386
3. 100-122 (single writer); 87-97 (SP_SAVE adjacent)
4. 131-135, 221-232, 205-207
5. 180-188
6. NOTHING (open report dead-vla-struct-conditional-store-temp, dead-vla-struct-int-from-vla-addr-store)
7. 194-215 for store base; NOTHING for STORE_INDEXED index (dead-vla-struct-store-index-undefined)
8. 313-339 for store bases; NOTHING for volatile (dead-vla-orphan-sweep-drops-volatile-load)
9. 441-455 (VLA/apply/SET_CHAIN scan); __builtin_frame_address is not in that scan, but codegen.c:4286 sets need_frame_pointer again (not read by me, only by program c1/f2)

**Tried.**
- a1/a2/a4 (out/): VLA passed to a call, to a helper, read back, struct copy out: always bails, same.
- b1/e1 (e3 is unclean: f() sums b[1], never written, so the hosts disagree; it proves nothing): dead VLAs with int/short/char/long long/double/struct stores, compound ops, 2-D VLA, in loops, two dead VLAs, VLA after dead VLA: same, kill path ran.
- f1: dead outer VLA with live inner, dead VLA before/after live one, dead VLA + __builtin_alloca, VLA in loop with goto out: same.
- c1/f2/e2: dead VLA with __builtin_frame_address(0), __builtin_return_address, -fstack-protector-strong, hard float: same (frame pointer clear ran at 453-454 for c1).
- a3: VLA pointer through VAR, pointer-to-VLA-array type: bails, same.

**Open.**
- Weak on cond 6-8: only the four open reports found; I did not try to find a new variant of them.
- Hidden 4th operand ops (SELECT, FMA, UMAAL, LOAD_INDEXED scale) as tainted users: reasoned from the code (not propagators, so they bail), no program.
- Loop-carried tainted temps (def after use in linear order) not tried.
- Frame-pointer clearing when frame_address is used: judged same, but I did not read why codegen restores it.
- Did not read the earlier card.

## `op_is_address_propagator`

- hash: 9f55d268e5
- status: draft
- report: dead-vla-struct-int-from-vla-addr-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for the ops through which dead_vla's taint scan lets a VLA address flow into a TEMP dest (ASSIGN, LEA, ADD, SUB, AND, OR, XOR).

**Needs.**
1. Returning 0 is safe (caller gives up and keeps the VLA).
2. Returning 1 requires the dest to still be an address inside the VLA (or harmless), so that later stores through it may be deleted.

**Checked by.**
1. dead_vla.c:221 caller returns 0 on a non-propagator.
2. NOTHING at this predicate: ADD/SUB/AND/OR/XOR with an arbitrary second operand can yield an address outside the VLA; this is the open report.

**Tried.**  The open report covers the ADD/XOR integer-derived case, and the conditional-arm case is also reported. Verification: out/a1.c (dead and live VLAs: fill loops, pointer bumps, `a + (k & 1)`, struct VLA, a live neighbour, stores to a global next to a dead VLA): all 6 lines ran, same at every -O.

**Open.**  Whether AND/OR/XOR of a tainted value with a constant is ever a valid in-VLA address (probably only as an alignment mask). Not probed.

## `operand_reads_slot`

- hash: 48c2c8fec2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if the operand is an lvalue of the local stack slot (no vreg) at offset `slot`, i.e. a load of the VLA base pointer variable.

**Needs.**  Trivial: a "no" would be unsafe here (a missed read keeps nothing alive), so exactness on the tag, lval, local and vreg tests matters, but each is a plain field test.

**Checked by.**  Lines 38-46 test lval, STACKOFF tag, local, no vreg, offset equality.

**Tried.** Verification: out/a1.c (dead and live VLAs: fill loops, pointer bumps, `a + (k & 1)`, struct VLA, a live neighbour, stores to a global next to a dead VLA): 9 of 10 lines ran (not 43), same. A struct-btype operand takes its offset from aux_data via irop_get_stack_offset, which is also right.

**Open.**  Reads of the slot through a non-lval address (LEA of the slot, then deref) are not recognised here; that is the caller's job.

## `operand_is_temp`

- hash: 8f6f3f00ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-lvalue TEMP vreg operand and stores its position.

**Needs.**  none beyond the types.

**Checked by.**  Lines 51-58 (lval, vreg sign, vreg type).

**Tried.** Verification: out/a1.c (dead and live VLAs: fill loops, pointer bumps, `a + (k & 1)`, struct VLA, a live neighbour, stores to a global next to a dead VLA): all 10 lines ran, same.

**Open.**  nothing.

## `operand_is_temp_lval`

- hash: de04617f5d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a TEMP vreg used as an lvalue (a dereference through the temp) and stores its position.

**Needs.**  none beyond the types.

**Checked by.**  Lines 64-71 mirror operand_is_temp with the lval test inverted.

**Tried.** Verification: out/a1.c (dead and live VLAs: fill loops, pointer bumps, `a + (k & 1)`, struct VLA, a live neighbour, stores to a global next to a dead VLA): all 10 lines ran, same.

**Open.**  nothing.

## `op_is_side_effect_free_tmp_def`

- hash: 5fb53408e9
- status: draft
- report: dead-vla-orphan-sweep-drops-volatile-load.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whitelist of ops whose TEMP-dest definition the orphan sweep may delete when the temp is unused (ASSIGN, LEA, ADD, SUB, AND, OR, XOR, SHL, SHR, SAR, MUL, ROR, ZEXT).

**Needs.**
1. The op itself cannot trap or have effects (no DIV, no calls, no loads): true for the list.
2. None of its source operands is a volatile lvalue read (ASSIGN/ADD etc. can carry a folded load).

**Checked by.**
1. The whitelist itself (line 240-261).
2. NOTHING in the predicate; open report dead-vla-orphan-sweep-drops-volatile-load.md. The caller at 347-351 only excludes an lval dest.

**Tried.**  The volatile case is the open report. Verification: out/a1.c (dead and live VLAs: fill loops, pointer bumps, `a + (k & 1)`, struct VLA, a live neighbour, stores to a global next to a dead VLA): all 6 lines ran (non-volatile orphans), same.

**Open.**  Whether an lval non-volatile source that faults (null deref folded into ADD) matters; undefined behaviour anyway.
