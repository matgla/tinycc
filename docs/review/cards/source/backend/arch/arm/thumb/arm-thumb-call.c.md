# source/backend/arch/arm/thumb/arm-thumb-call.c

## `thumb_emit_arg_move`

- hash: 4d329e158b
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Emits the code that puts one outgoing call argument (register copy, local address, 1-4 word by-value struct, 32/64-bit
operand, immediate) into its AAPCS register(s); no return value.

**Needs.**
1. A REG move with src == dst emits nothing and any other REG move is a plain mov.
2. LDRD / LDM / LDMIA of a struct or 64-bit value only run on a 4-byte aligned source address (packed members, pointers through memory included).
3. LDRD offsets are multiples of 4 within 1020 and the base is 4-aligned; Rt2 / the list do not include the base (LDRD writes Rt first).
4. The frame fast path (146-192): every word's offset encodes, a destination that equals sp/fp is never loaded through it, and the
   16-bit LDM form has last <= r7, a base outside the list, offset % 4 == 0.
5. Generic struct path: the base address register is not overwritten by a word load before the later words are read (base inside
   the own destination range, per-word loop 225-258), and LDM never has SP/PC in its list.
6. The scratch taken for the struct base (195) or an offset (239, 253) is none of the argument registers already written or still
   to be read.
7. 64-bit MOP: a pointer base in dst/dst_hi survives until both halves are loaded; spill/param LDRD offsets are in range and aligned.
8. 32-bit MOP: load width and signedness follow mop->btype / is_unsigned; deref of REG/SPILL/IMM/SYMBOL loads through the right base.
9. Every register an operand reads is in arg_move_read_set, every register written is in arg_move_write_set, so the scheduler orders it.
10. Frame offsets are the biased ones (fp_adjust_local_offset) whenever the code addresses sp, also while a scratch push is open.

**Checked by.**
1. line 93 (src==dst), 95.
2. line 70-87 struct_src_addr_aligned4 (underalign_hint, raw offset & 3), used at 170 and 203; 133/134 and arm-thumb-emit.c: try_ldrd_pair (abs_off & 3).
   64-bit MOP LDRD at 301: mop.align4 && !underalign_hint. Line 123-138 (2-word LDRD from frame) has no own alignment test: only try_ldrd_pair's offset test.
3. try_ldrd_pair (arm-thumb-emit.c:1264), line 133 (dst_hi / base_dst != ldrd_base), 230 (dst, dst_hi != base_addr_reg).
4. line 159 (size 0 when dst is the base), 163, 170 (last <= R7, base outside list, off & 3).
5. line 213-214 (LDM keeps base out of the range); for the word-by-word loop NOTHING in this function: arm-thumb-call.c: thumb_emit_parallel_arg_moves
   only orders against OTHER pending moves, and in the tested programs the pointer is always staged in r4 first.
6. NOTHING in this function (get_scratch_reg_with_save(0), 195); line 239 excludes base and dst for the offset scratch.
7. line 271 (mach_op_64_names_memory), 293 (excl of both dst regs), 302 load_from_base preserves a base equal to dst (comment at 296).
8. line 372, 392, 404, 414, 426, 446 pass btype / is_unsigned.
9. arm-thumb-call.c: arg_move_write_set 485-505, arg_move_read_set 513-535 (REG operand only).
10. fp_adjust_local_offset at 128, 153, 322; tcc_machine_addr_of_stack_slot for the scratch case.

**Tried.**
- 5: structs of 2/3/4 words from pointers in r0..r3 as the only/last use (e2.c p1-p17), with other args around: pointer is staged in r4, base never in range, no fault.
- 6: global structs (SYMBOL base through scratch) next to scalar args in every position (d1.c), large frames and alloca (a4.c, a5.c): same.
- 2: packed structs of 8/12/16/20 bytes through pointers at offsets 0-7 (b1.c, b1b.c): correct (unsigned char members; first run differed only by my char signedness).
- 7, 8: 64-bit and narrow signed/unsigned args from pointers, volatile globals, arrays, spills (c1.c, g1.c): same.
- 4, 10: locals at odd offsets, char arrays, large frames with fp (a5.c, a4.c): same (a4 "missed": the struct-in-frame paths did not run there, a5 covers them).
- Structs at -O0..-Os mixed with 64-bit args, IMM64, local address (a1.c, a3.c, c2.c): same.

**Open.**
- Coverage was 35-55 percent of the lines per program; never ran: 124-136 (2-word LDRD from frame) in most programs, 237-244 and 253-256
  (offset-register fallback), 335-344 for 64-bit generic halves, 410-438 (IMM deref, FRAME_ADDR deref), 474-478 (IMM64).
- CHAIN_REL operands (nested functions / static chain) and THUMB_ARG_MOVE_LOCAL_ADDR with is_param were not attacked.
- Condition 5 and 6 rest on the caller / allocator; a struct whose address register lies inside its own destination range was not produced.
- Weak review: no new bug, nothing known met (global-addr-hoist-drops-underalign.md concerns packed _Complex args and was not triggered).

## `tcc_gen_machine_func_call_mop`

- hash: 4df8fa0118
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Emits the machine code of one IR call: saves live caller-saved registers (and R9) to the nested-save area, places stack arguments and the parallel register-argument moves, branches (or tail-jumps), moves the result out, and reloads the saved registers.

**Needs.**
1. Every register live across the call (R0-R3 holders, ra caller-save mask, R9) is stored before argument setup and reloaded from the same slot after; save and restore slot numbering agree (R9 slot 0, others packed).
2. With VLA/alloca (func_dynamic_sp) save and restore address the slots FP-relative.
3. An indirect target in R0-R3 survives argument placement (moved to a safe register, or read from its argument register when it is also an argument).
4. Scratch registers used while placing stack arguments never hold a value that a pending register move still reads, nor an identity argument, nor the target.
5. A call with more stack arguments than the reserved area opens an SP window; every SP-relative access inside it adds the bias, no scratch PUSH happens inside, and the window is closed before the result is moved and registers reloaded.
6. Tail call: target moved out of R4-R11 before pop; only callee-saved registers and LR popped; frame torn down exactly (alignment pushes skipped).
7. R9 reload is skipped only for a callee in this module or a noreturn callee; never for an import.
8. Return value (32/64-bit, float, struct, drop_value) is moved out before the saved registers are reloaded, so a reload into the result register cannot clobber it.
9. Special callees (__tcc_dmb, __tcc_mc_, __tcc_ax_, vfp_ret_ld/st, inline copy) get exactly the operands they read; a dropped move into R1/R2 is dropped only for those.
10. Noreturn call in a leaf saves LR in a cold push with no stack arguments.

**Checked by.**
1. 3195-3199 mask, 3247-3263 save, 3544-3571 restore (mirrored loops; slot 0 for R9 in both).
2. 3255 and 3541 (both test func_dynamic_sp).
3. 3295-3297 and 3307-3337 (3310 requires target_arg_reg < 0).
4. 3381-3423 (masks), 3427 presave; the scratch choice itself is in place_stack_arguments / find_call_scratch, not in this function.
5. 3275-3282, 3513-3524 (ICE when a scratch PUSH happened inside); the window is allowed in ir/codegen.c:4344 only without VLA/alloca/FP.
6. 3452-3479: relies on pushed_registers; R9-free tail only because codegen disables tail calls under text_and_data_separation.
7. 3221-3222, 3547.
8. 3534 handle_return_value_mop precedes the reload loop 3537-3573.
9. 3137-3153, 3351-3368 (the filters drop only non-IMM64, non-STRUCT moves into R1/R2).
10. 3489-3493 (ICE on stack args).

**Tried.**
- 3, 4: indirect calls through function parameters, tables, returned pointers, with the target also an argument, 5-12 int arguments, 64-bit and mixed narrow/float/double arguments (a1, a3, b1-b3, f3): same.
- 1, 8: many live values across several calls with 5 int / 6 long long / mixed arguments, with and without alloca (b2, f1): same; line 3255 (FP-relative save) never ran in any program, so 2 is attacked but not reached.
- 5: calls passing 320-byte structs by value (window opened, lines 3280-3281, 3523 ran in d1) between calls with small arguments and live locals: same.
- 8: HFA/float/double struct returns through pointers (f2): same.
- 9: memcpy with variable/constant size (d3, e1): same (d3 first reported o0 because my program read uninitialised bytes; fixed in e1).
- 6, 10: pure-forwarding wrappers with stack args (d2) reached 3453-3457 only partly; noreturn die() in a non-leaf function did not reach 3490.

**Open.**  Weak: roughly 117-135 of 208 lines ran. Never reached: tail-call target move and pop (3452-3460, 3469-3478), noreturn leaf push (3490-3501), dyn window inside alloca functions (excluded by codegen), pre-save of an indirect target in R0-R3 (3313-3335), FP-relative nested saves (3256-3257), the __tcc_mc_/__tcc_ax_/dmb/vfp_ret paths (atomics, asm, hard-float struct return were not tried), inline-copy R2 filter (3353-3358). Condition 4 depends on place_stack_arguments / find_call_scratch, not reviewed. No known bug from docs/bugs/README.md was hit.

## `place_stack_arguments`

- hash: 968743dbe1
- status: draft
- report: none
- by: Claude Sonnet 5.5 (medium), 2026-12-04
- kind: fact

**Says.**  Stores every outgoing stack argument of a call into its SP-relative slot; when some 32-bit immediate arg lies above offset 4092 (and there are at least two), it places the other args first and then the immediates sorted by 4 KB window through a base register rb = sp+window and a value register rv.

**Needs.**
1. The windowed path is taken only when an immediate is out of the direct STR range, and its decision uses the same predicate (is_simple_imm_stack_arg) in the counting loop, pass 1, the item collection and the fallback, so each stack arg is stored exactly once.
2. is_simple_imm_stack_arg is true only for a plain 32-bit constant (not 64-bit, struct, complex, deref, register or VFP arg), so `(uint32_t)imm.val` is the exact slot content.
3. rv and rb are two different registers, neither SP nor PC, and each is dead across arg setup: not live, not read by a pending register move, the call target, a VFP composite load, or an identity register argument.
4. rv and rb are not clobbered between their set-up and the store that uses them: not by load_immediate(rv), th_add_imm / load_full_const for rb, or the store fallback.
5. rb = SP + window is computed with SP at its final call-time value (no push/pop between) and a window that is a valid add encoding or goes through load_full_const; disp = off & 0xFFF is within the str.w range.
6. The cached value in rv (cur_val) is still in rv when reused, including across a window change; the cached base (cur_window) is still valid in rb.
7. Sorting items by window/value/offset places every immediate at its own offset: no slot is dropped or duplicated; the comparator is a consistent total order.
8. Pass 1 (non-immediate args) stores no slot that an immediate also owns, and the immediate pass does not destroy anything pass 1 left for later (registers read by struct, 64-bit or reg args).
9. scratch_global_exclude is restored and `items` freed on every exit from the windowed path; the no-register fallback (items == NULL) stays correct.
10. Using LR or IP as rv/rb is safe (LR already saved by the prologue, IP is not the call target).

**Checked by.**
1. arm-thumb-call.c: 2083-2095 (one predicate, and `th_no_stack_arg_group` selects the inline path); 2108, 2141, 2161 use the same predicate.
2. 1906-1907 (is_simple_imm_stack_arg) — line 2143, 2164 cast to uint32_t.
3. 2119-2129 (distinctness, SP/PC, range); liveness from find_call_scratch 1271/1280-1292; pending move sources, identity regs and VFP sources: func_call_mop 3396-3423 (scratch_global_exclude and arg_move_dst_mask & ~src). Call target: NOTHING in find_call_scratch itself — it relies on liveness at the call instruction (see Open).
4. 2170 adds rv and rb to scratch_global_exclude; 2214 fallback excludes both.
5. 2191-2197 (valid-opcode test, else full-constant + add); 2211 store_word_to_base with disp<=4092. SP unchanged: only by the callers (find_call_scratch never pushes) — no line in this function re-checks it.
6. 2189 (rb reloaded when window changes), 2204 (rv reloaded when value changes); nothing else writes rv/rb because of 4.
7. 2167 sort with stack_imm_arg_cmp (1913-1923, window, value, offset; offsets are small ints, no overflow).
8. 2104-2111 (pass 1 first, skipping exactly the simple ones); slot overlap between args: the ABI layout (not checked here).
9. 2221-2222; early return at 2153 happens before the exclude mask is changed and before `items` exists. 2131-2154 the fallback.
10. NOTHING in this function (only the prologue saving LR for any non-leaf function with a call, and 3342 call_target_regs which find_call_scratch does not consult).

**Tried.**
- Condition 3, 10: 19 programs through judge (a1-a4, b1-b4, c1-c4, d1-d7): a call with a 4.4 KB struct by value, followed by 2 to 5 int constants (also equal constants, negative, narrow unsigned char/short, float, variadic); caller with 10-12 live values, parameters passed identity in r0-r3, register moves with permuted arguments, indirect call through a function pointer (parameter in r4, or in r0-r3), two struct args giving two windows, a struct after the first immediates (windows 0 and 1 mixed). All "same", 61-62 of 86 lines ran. The asm showed rv=ip, rb=lr in the identity case, which is safe since LR is pushed.
- Conditions 6, 7: d1 (two windows, repeating values across windows and out of order) same.
- a1 and d2 were unclean (signed overflow in my program) and were repaired in d2; a1 was dropped in favour of the later programs.

**Open.**
- Lines 2123-2125 (swap s1<s0), 2135-2153 (no stable registers or malloc failure), 2196-2197 (offset window not encodable by add imm), 2214-2217 (store fallback) and 2185 for the case window==0 mixed with another window only partly (d1 ran 2185) never ran: I could not make find_call_scratch run out of registers because LR and IP are always available in a non-leaf function; the fallback loop at 2137-2152 is the same as the inline path and was not exercised in a windowed context. The window value 4096*k is always a modified immediate for k < 256 (sizes under 1 MB), so 2196 is hard to reach.
- The call target in IP/LR, and a tail call with stack args (tail_call_pending), were not tried; find_call_scratch does not exclude call_target_regs by itself.
- No new bug found; no known bug from docs/bugs met. The result is weak: 19 programs, one path (struct before immediates), and no hit.

## `tcc_get_abi_softcall_name`

- hash: 743fb56674
- status: draft
- report: fcmp-softcall-name-from-operand-bits.md, complex-mul-result-temp-not-held-across-widening.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns the name of the library function that carries out a floating-point IR op, chosen by op, operand/result
width and integer signedness (NULL if there is none).

**Needs.**
1. FADD/FSUB/FMUL/FDIV/FNEG/FMIN/FMAX: double helper exactly when the values are 8 bytes.
2. FCMP: the helper sets NZCV the way the VT_CMP consumer reads it.
3. FCMP: both operands have the width of src1, and src2 is not NULL.
4. CVT_FTOF: the 4/8 pair picks f2d/d2f; no other width (half, bf16, complex) arrives.
5. CVT_FTOI: width and signedness are those of the destination.
6. CVT_ITOF: width and signedness are those of the source (bitfields, _Bool, narrow types included).
7. CVT_ITOF: float or double result follows the destination.
8. No complex operand arrives (one scalar helper would handle half of it).
9. The returned name binds to the library function, not to an unrelated symbol of the program (fmin/fmax are not
   reserved in every program).

**Checked by.**
1. 5759; `gen_op` converts both operands to one type first.
2. NOTHING (report: fcmp-softcall-name-from-operand-bits.md).
3. 5844; `gen_op` conversions; `tcc_ir_gen_f` passes both operands.
4. 5808-5817; `softfloat.c: ir_put_soft_call_fpu_if_needed` (equal sizes), `cast.c: gen_cast` (half, bf16, complex first).
5. 5829-5837; `cast.c: gen_cast` makes the destination int or long long and narrows afterwards.
6. 5878-5879; `_Bool` has size 0 here and takes the 32-bit path, which gives the same value.
7. 5755.
8. `cast.c: gen_cast_complex_runtime` and `gen/op/complex.c` split into parts.
9. NOTHING (`softfloat.c:46` uses `external_global_sym`, which returns an existing symbol of that name).

**Tried.**
- 9: not run. FMIN/FMAX come from yasc `@min`/`@max`, which the host compilers cannot build.
- 3-8 (guarded, also attacked): bitfields and narrow sources to float/double, float to narrow/enum/_Bool/_BitInt,
  _Float16, long double mixes, complex arithmetic. No wrong helper seen. The complex programs found the slot bug in
  the second report, which is not in this function: o0 programs `out/c.c` (`cd`), `out/g.c` (`q2`), `out/h.c` (`q6`),
  `out/j.c` all belong to complex-mul-result-temp-not-held-across-widening.md.

**Open.**  FMIN/FMAX arms (5773-5776, 5795-5798) never ran. The new bug is wrong at every level (-O0 to -Os, `out/j.c`).
A user definition of `fmin`/`fminf` next to `@min` is untested. Hardware-FPU configurations were not tried.

## `place_stack_arg_struct`

- hash: 811ee4f33d
- status: draft
- report: byval-stack-struct-ldrd-packed-source.md, complex-narrow-int-argument-size-differs-caller-callee.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Emits the copy of the stack part of a by-value struct or complex argument from its source (frame, incoming parameter, pointer, symbol) to `[sp+stack_offset]`.

**Needs.**
1. Source offset and length are the stack part: skip the words passed in registers, copy `ceil(size/4)` words.
2. `mop` names an address (a register operand holds a pointer, not the value).
3. LDRD/LDM only when the source address is 4-aligned.
4. Reading `words*4` bytes stays inside readable memory.
5. Every SP-relative address (source and destination) includes any SP movement in force (push, memcpy save, call window).
6. No register written here holds a value read later: a later stack argument's source, a register-move source, the call target, the struct base.
7. A helper call (memcpy, `__tcc_wcopy_N`) returns here and its clobbers (r0-r3, ip, lr, r9) are preserved where live.
8. Emitted instructions do not change flags that are still live.
9. Immediate offsets out of encoding range have a correct fallback.

**Checked by.**
1. 973-976.
2. NOTHING (693 assumes it; arm-thumb-call.c:1976 diverts only 64-bit complex register pairs).
3. 991, 1021, 1227, 1142: type alignment only, not the address (byval-stack-struct-ldrd-packed-source.md).
4. NOTHING (976 rounds up; an alignment-1 struct of size 41 reads 44 bytes).
5. 995 + 1012 on the large path; 1080-1081 for the source. Small-path destinations (1207, 1232, 1234, 1246): NOTHING if `struct_sc` (1094) had to PUSH.
6. Large path: 991 with arm-thumb-call.c: call_live_regs. Small path: 1109 (base in LR), 1110/1128 (IP). `data1`/`regs[0]` = LR unconditionally (1108, 1152): NOTHING for a call target pre-saved into LR (arm-thumb-call.c: func call, `safe_reg`). `arg_move_dst_mask` registers (1156) are not checked against later stack arguments' sources: NOTHING.
7. 1037-1042 (memcpy, r9); arm-thumb-call.c:906-909 (stub with a tail call); ir/codegen.c disables tail calls with stack arguments, so the memcpy at 1039 is never a jump.
8. 1003, 1008, 1014, 1019 `flags_safe()`; the loop in thumb_emit_word_copy_r0_r1 (941) sets flags: NOTHING here, assumes none live at a call.
9. 1005-1020 fuse fallback, 1084, 1198, arm-thumb-call.c: load_struct_word_into / store_word_to_stack_keep.

**Tried.**  All "same" unless noted; attacked, not guarded.
- 2: `_Complex short`/`signed char` after four ints (i, m, o, r, t.c): i, r, t.c o0, the known caller/callee size report complex-narrow-int-argument-size-differs-caller-callee.md (r.c prints 7510, hosts 907510; i.c 7510/610 for 7622/666); m.c and o.c irexec only (output right). No separate failure seen for the register-operand case.
- 4: not tried (not observable under the judge).
- 5: global/pointer/frame/parameter sources, large offsets, VLA (e, f, j.c). No program made `struct_sc` push.
- 6, LR target: calls through pointers with struct stack arguments (a, b, c, d, g, h.c, plus 27 generated p_*.c only inspected in asm): the target went to a callee-saved register or the run did not differ; none showed `blx lr`.
- 6, later sources: several struct arguments from computed pointers under register pressure (s, u, v, w.c); line 1158 never ran.
- 8: not tried.
- Nested-function (static chain) source (k.c): rejected by the hosts, no verdict.

**Open.**
- Lines never run: 1064-1065 (FRAME_ADDR source), 1110, 1116-1126 (base in LR, no free register), 1158, 1178, 1189-1191 (negative source offset).
- `default` case of get_struct_base_addr_mop (729-733) releases the scratch it returns; if that scratch was PUSHed the address is lost. Not reached.
- Once the narrow-complex size report is fixed, check that a 4-byte complex held in a register is not read as a pointer (condition 2).
- o.c and m.c got an `irexec` verdict (O1, `chk`, regalloc) that I did not investigate; it is in the callee, not this function.

## `thumb_inline_atomic_call`

- hash: 4f891e18af
- status: draft
- report: inline-atomic-scratch-restore-clobbers-result.md, atomic-fetch-op-on-pointer-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Emits a `__tcc_ax_*` call as the load, store or exclusive loop itself, leaving the old (or loaded) value in the result, and may emit the following `CMP; JUMPIF EQ` as the loop's exits.

**Needs.**
1. Name, size, flags and argc match what the front end builds.
2. Materialising one operand does not overwrite another operand or a live value.
3. No scratch that is restored after the sequence is the result's register.
4. old, status, new value, pointer, operand are distinct registers where STREX and the loop require it.
5. A narrow compare-exchange compares the zero-extended expected value.
6. The CMP-immediate shortcut is used only when mops[1] is a constant value, not an address to read.
7. Ordering: acquire/release/seq_cst give the matching instructions or DMBs.
8. No literal pool or IT block splits the loop; its branches reach.
9. Fusion only when the CMP is exactly "old == expected" on 32 bits and no one else needs the CMP, its flags or the old path.
10. Fusion skips no pending scratch restore and no trailing DMB.
11. The rehearsal's size of this code bounds the real one (narrowed branches elsewhere rely on it).
12. The fused CBZ on status reaches its target.
13. Flags live across the call are not relied on (the loop sets them).

**Checked by.**
1. 2719-2721; `atomic.c: inline_atomic_access, inline_atomic_rmw`
2. 2734, 2771, 2799 for operands already materialised; for operands not yet materialised only the allocator's liveness at the call (`get_scratch_reg_with_save`)
3. NOTHING (broken: report)
4. 2830-2852
5. 2839-2848, 2765
6. NOTHING (2763 tests kind only, not needs_deref; cas_branch_expected_is does test it)
7. 2743, 2778-2790, 2855, 2862, 2995; `atomic.c: atomic_order_flags`
8. 2881, 2929, 2953, 2988
9. 2812-2814; `codegen.c: ir_codegen_offer_cas_branch`
10. 2813, 2859-2861
11. NOTHING (2860 reads `saved`, which a modelling dry run leaves 0, so a dry pass can fuse what the real pass does not; out/n.c has saved scratches)
12. 2916-2917 (cbz_forward_ok_biased)
13. NOTHING in this function (a call is assumed to clobber flags)

**Tried.**
- 3: out/n.c is a hit. out/o.c (fetch_add/exchange with constants, same pressure): same. out/q.c (two acquire loads): missed.
- 6: out/c.c, expected pointer is a constant address: same; lines 2765-2767 did not run in it, so the operand did not arrive as a dereferenced constant.
- 11: out/m.c and out/n.c (pressure plus branches): only the failure of condition 3 was seen.
- 13: out/h.c k4, compare reused across a fetch_add: same.
- 1: out/b.c (`__atomic_add_fetch` / `__atomic_fetch_add` on an `int *` object) is refused by the front end (judge
  `error`), reduced in out/ptr_fetch.c: report atomic-fetch-op-on-pointer-rejected.md (added at verification).
- out/j.c has no main (judge `rejected`), out/n_noinl.c has no -minline-atomics (judge `missed`): dump helpers only.

**Open.**
- ARMv7-M paths (2747-2753, 2782-2790) never ran: neither -march=armv7-m nor -mcpu=cortex-m3 by pragma reached them (2996 neither). Memory ordering was not tested at all; the judge is single-threaded.
- 2827 (desired in the result's register under fusion) and 2858 are in no coverage listing that was read (a hit prints none).
- Condition 2 rests on liveness reaching the call for every param; l.c, g.c and d.c showed no difference, which does not prove it.
- Condition 11 was not turned into an out-of-range branch.

## `struct_src_addr_aligned4`

- hash: 965fe6c607
- status: draft
- report: byval-stack-struct-ldrd-packed-source.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns true when the by-value struct source address is provably 4-aligned (so LDRD/LDM may be used).

**Needs.**  1. packed/underaligned source member is refused
2. type align >=4 implies the address is aligned
3. otherwise the frame offset (spill/frame/param) is a multiple of 4 and the base (SP/FP) is 4-aligned

**Checked by.**  1. line 70 (underalign_hint); whether every packed source sets the hint was not checked here: open report byval-stack-struct-ldrd-packed-source.md
2. line 72 trusts the type; guaranteed by C (an address of a struct S is aligned for S) except for packed-member sources (same report)
3. lines 79/81/83 test the raw offset; base alignment argued in the header comment (SP 8, FP 4, bias terms multiples of 4)

**Tried.**  p1.c: unsigned-char structs of 7/12/16/40 bytes in a frame with odd-sized pad locals passed in regs and on stack: same (only lines 70-71 ran: underalign_hint was set, the function returned false before line 72). p2-p4: lines 70, 72-73 ran (type align >= 4); the switch lines 74-85 were never reached.

**Open.**  Switch lines 74-85 not run by any program: needs a struct_src_align<4 source in a spill/frame/param. Packed case is the open report.

## `arg_move_write_set`

- hash: 8957f1386f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the mask of every register an arg move writes: dst_reg plus the hi register or the extra struct words.

**Needs.**  1. all registers the emitter writes for the move are in the set (IMM64 hi, MOP hi, STRUCT words)
2. MOP with dst_reg_hi==0 means single-register

**Checked by.**  1. lines 494-506 cover the three kinds; build_reg_move_* set dst_reg_hi/struct_word_count
2. line 498 (hi>0) ; R0 can never be the hi register of a pair

**Tried.**  p2.c, p3.c, p4.c: structs 2-4 words and 64-bit arguments with swapped/crossing sources: same. p2.c ran 16 of 17 lines, the IMM64 case (494-496) included; only the MOP hi register (499) never ran.

**Open.**  MOP with dst_reg_hi set (499) never ran; temp registers used by emit of MOP (scratch) are not part of the set.

## `arg_move_read_set`

- hash: 567758ae7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the mask of registers an arg move reads at emit time: REG source, or the register(s) of a MOP/STRUCT whose operand is a register.

**Needs.**  1. every register read at emit time is in the set
2. MOP/STRUCT operands that read registers other than via MACH_OP_REG (e.g. a base register of another operand kind) are covered

**Checked by.**  1. lines 519-531
2. line 525 returns 0 for every non-REG operand: relies on get_struct_base_addr_mop/mach_ensure_in_reg for those kinds using only scratch registers

**Tried.**  p2.c p3.c p4.c: *p arguments with the pointer in argument registers and crossing REG moves: same.

**Open.**  Non-REG operand kinds whose emission reads a live arg register (CHAIN_REL default path of get_struct_base_addr_mop) not constructed.

## `arg_move_redirect_read`

- hash: 3701122c60
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites reads of register `from` in a move to `to` after the scheduler copies `from` into a temp.

**Needs.**  1. every read of from (arg_move_read_set) is redirected
2. r1 of a REG operand that is PREG_NONE is never equal to from

**Checked by.**  1. lines 541-552 mirror arg_move_read_set; the two must agree and do (REG src, MOP/STRUCT REG r0, r1)
2. from is a hardware register

**Tried.**  p2.c, p3.c: cycle shapes (t(a,b,p){f(*p,a,b)}) -- the function never ran in p3 (lines 547-552 uncovered in p2 too); the scheduler found an acyclic order.

**Open.**  Mop-path redirect (547-552) never exercised; no program found that forms a cycle through a struct move.

## `store_word_to_stack_keep`

- hash: ed60564d85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores src_reg at [SP+offset], via a scratch register if the offset is out of immediate range, avoiding `keep` registers.

**Needs.**  1. the scratch is not src_reg or in keep
2. a PUSHed scratch bias (+4) is applied
3. offset reachable by LDR/STR reg form

**Checked by.**  1. line 663 mask
2. line 665
3. load_immediate handles any 32-bit offset

**Tried.**  p4.c: 4400-byte struct argument made the large-offset path run (7 of 7 lines): same.

**Open.**  Interaction with SP-relative offsets when scratch is saved by PUSH in a VLA/frame-less function not run.

## `store_word_to_stack`

- hash: d33ad9049b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores a word to the outgoing stack area with no registers kept.

**Needs.**  none beyond the types

**Checked by.**  trivial wrapper

**Tried.**  ran (3 of 3 lines) in p1, p3, p4: same.

**Open.**  nothing

## `store_word_to_stack_safe`

- hash: 3f1cfeac48
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores a word to the stack keeping the struct base register intact.

**Needs.**  none beyond the types

**Checked by.**  trivial wrapper of store_word_to_stack_keep with 1<<base_addr_reg

**Tried.**  ran (3 of 3 lines) in p1, p2: same.

**Open.**  nothing

## `get_struct_base_addr_mop`

- hash: 470846a1a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Materialises the address of the struct a MOP names into a register (default_reg or the operand's own register) and returns it.

**Needs.**  1. the returned register holds the struct address
2. REG operand with needs_deref: the register itself is the address
3. only default_reg (or scratch released by mach_release_all) is clobbered; default path releases the scratch before returning it

**Checked by.**  1. one case per kind, lines 688-734
2. line 693
3. line 732: mach_release_all restores the scratch BEFORE the caller uses r -- if mach_ensure_in_reg pushed a scratch the returned register is popped/restored, but by contract exclude 0

**Tried.**  p1/p2/p4: SPILL/FRAME_ADDR/REG/PARAM kinds ran partly; default/SYMBOL/needs_deref spill not reached.

**Open.**  Default path (CHAIN_REL) at 728-733: returned scratch is released immediately, so a caller that later emits code that allocates a scratch may reuse it; not constructed.

## `build_reg_move_struct`

- hash: 671b65901a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a STRUCT move for a struct passed in 1-4 registers and marks the registers in call_site map.

**Needs.**  1. words 1..4 else no move is built but the registers are still marked
2. src_align passed through

**Checked by.**  1. lines 744, 754; loc->reg_count is capped by the ABI to 4 for struct regs
2. line 751

**Tried.**  p2-p4 ran all 8 lines: same.

**Open.**  words==0 or >4 would mark registers with no move: unreachable per ABI.

## `build_reg_move_64bit`

- hash: e343b686a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends the moves for a 64-bit register argument: two REG moves, an IMM64 or a generic MOP pair.

**Needs.**  1. identity halves skipped
2. REG halves that cross are scheduled by the parallel-move scheduler
3. needs_deref REG goes through the generic path

**Checked by.**  1. lines 766, 768
2. caller scheduler uses read/write sets
3. line 763 !needs_deref

**Tried.**  p2.c: 14 of 18 lines; the generic MOP path (782-785) did not run.

**Open.**  MOP generic path 782-785 not reached.

## `load_struct_word_into`

- hash: 2a44fba6de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads one struct word at [base+off] into reg, via register-offset when off is out of range.

**Needs.**  1. reg != base_addr_reg when the fallback is used (load_immediate clobbers reg before the ldr)

**Checked by.**  1. callers pass LR as reg (line 1121) and base from get_struct_base_addr_mop(mop, ARM_LR) -- b may equal LR; then the immediate load clobbers base. Line 1110 sets data1 away from LR in the other caller; line 1121 is guarded by the caller's own reasoning, not here

**Tried.**  p1.c, p2.c ran lines of it but not the fallback 876-877 (offsets stayed within LDR range); p4.c did not run it at all.

**Open.**  Caller at line 1121 (reg == ARM_LR, b may be LR when mop is a spill/frame) with off > 4095 not constructed; needs a struct arg with an out-of-range offset.

## `thumb_copy_stub_call`

- hash: 00f93085cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces the inline word copy by a BL to __tcc_wcopy_N when the sizes and libtcc1 permit; returns 1 if emitted.

**Needs.**  1. size multiple of 4, words in [max(3,min), MAX]
2. the stub exists in the linked libtcc1
3. tail_call_pending is cleared around the BL
4. stub clobbers only r0-r3, IP, LR

**Checked by.**  1. line 895
2. line 899
3. lines 906-909
4. contract in the comment (libtcc1 asm, not read)

**Tried.**  p4.c ran it (14 of 15 lines; 900 is the no-stub return): same.

**Open.**  libtcc1 stub body not reviewed.

## `thumb_emit_word_copy_r0_r1`

- hash: e4b961b7d5
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies size bytes from [r1] to [r0] with LDM/STM unroll, loop or stub, plus a byte tail.

**Needs.**  1. both addresses word-aligned (LDM/LDRD)
2. loop count and branch range
3. tail offsets after the loop
4. only r0-r3,ip,lr clobbered; r0/r1 advance not relied on

**Checked by.**  1. caller line ~1026 (only with aligned source: struct_src_addr_aligned4 / open reports for packed sources)
2. line 943 tcc_ice on range
3. line 965 uses left*4+b with r0/r1 post-incremented? loop writeback advances r0/r1 so offsets after unrolled blocks are relative: correct only if left counts the remaining words
4. by design

**Tried.**  p4.c: 4400/200/79-byte structs (25 of 33 lines): same. Ran: the stub call, the LDM/STM/SUBS/BNE loop (936-947, not the 944 tcc_ice), the left==2 and left==1 tails. Not run: the unrolled LDM/STM path (928-931), left==3 (950-951), the byte tail (965-966).

**Open.**  Unroll path, left==3 tail and the byte tail not hit (so the byte offsets after a written-back r0/r1 are untested).

## `find_call_scratch`

- hash: 7301dfa34e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks a register free at this instruction to use as scratch during argument marshalling, else IP.

**Needs.**  1. register not live and not in the exclusion set
2. FP/SP/PC/R9(GOT) never returned
3. callee-saved regs only if pushed
4. arg_move_dst_mask regs are overwritten later

**Checked by.**  1. liveness query lines 1271, 1292
2. lines 1272, 1289-1291
3. line 1281
4. line 1306; R_IP fallback at 1315 may itself be live (see find_call_scratch_free)

**Tried.**  p1, p2, p4: only the standard path ran (7 of 25).

**Open.**  Extended and pre-move paths (1277-1311) not exercised.

## `find_call_scratch_free`

- hash: 39ddbac790
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Like find_call_scratch but returns -1 instead of IP when IP is not free.

**Needs.**  1. -1 whenever the result would be an occupied IP

**Checked by.**  1. lines 1326-1331

**Tried.**  p1, p2: ran 5 of 10 lines; the IP-busy check 1328-1332 not hit.

**Open.**  IP-busy path not exercised.

## `tcc_gen_machine_predicated_alu_mop`

- hash: 3f97e8c11c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits `IT <cond>; rsb.w dest, src2, #0` so that the SELECT dest register becomes `-src2` when the condition holds (else-identity SELECT is skipped by the caller).

**Needs.**
1. dest is a plain register (not spilled, not deref): else the old value is not in the scratch and the false path would write garbage.
2. The SELECT's else-arm is the same register as its dest, so the false path is a no-op.
3. src2 is 32-bit; op is `0 - src2`.
4. Whatever mach_ensure_in_reg emits before the IT does not change flags the condition reads.
5. IT + rsb.w stay together (literal pool does not flush between them).

**Checked by.**
1. arm-thumb-call.c: tcc_gen_machine_can_predicate_alu (`dest.needs_deref`) and if_convert.c: tcc_ir_ifconv_match_predicated_select (mdst.kind == MACH_OP_REG).
2. if_convert.c: tcc_ir_ifconv_match_predicated_select (`mdst.u.reg.r0 != mels.u.reg.r0`).
3. line 4528-4532 of the gate (op SUB, src1 imm 0, no 64-bit).
4. NOTHING here (loads of src2 emit LDR, which leave flags alone).
5. line 4548 (reserve 8 bytes).

**Tried.**  For 4: a1.c (abs through pointer, two selects, various cond) judged "same", all 12 lines ran.

**Open.**  mach_ensure_in_reg on a constant src2 or a high register not examined; the SUB's own dest is ignored (single-use is checked by the matcher).

## `spill_block_copy_plan`

- hash: 75a57534fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sizes (and with `emit`, emits) a chunked LDM/STM copy of nwords between two base-relative slots, or returns -1.

**Needs.**
1. regs[0..n) are ascending, distinct, not base/rb; the LDM base `la` is in the list (no writeback) and rb is not.
2. Narrow forms only when every register and rb is r0-r7.
3. Each chunk has at least two words; both address adds encode.
4. Source and destination do not overlap in a way that chunking changes.

**Checked by.**
1. caller builds low/all by ascending scan, rb = lowest free and excluded from the lists; la chosen from the list (lines 4715-4719).
2. line 4699-4701.
3. lines 4708-4709, 4727.
4. tcc_gen_machine_spill_block_copy_free: distinct spill slots (not checked in this function).

**Tried.**  a3.c judged "same": 37 of 40 lines ran, no difference at any level.

**Open.**  all_low is taken over regs[0..k) rather than the first n, so it is only conservative. The literal pool is not reserved before the sequence.

## `tcc_gen_machine_spill_block_copy_free`

- hash: 4705fe1f58
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces an LDR/STR-per-word spill copy by LDM/STM chunks through registers free at this instruction, or returns 0 having emitted nothing.

**Needs.**
1. The registers used are really free throughout the instruction (also_free is the caller's promise).
2. Base is not among them; SP, PC and global scratch excluded.
3. Offsets are word aligned.
4. Chosen plan is smaller than plain.

**Checked by.**
1. tcc_ls_find_free_scratch_reg loop (4767-4773) and `also_free & 0x100F`; also_free itself: codegen.c caller (not re-derived).
2. line 4765.
3. line 4763.
4. lines 4800-4805.

**Tried.**  a3.c "same", 33 of 40 lines ran.

**Open.**  also_free is trusted; not checked for registers that hold a pending result of the instruction.

## `block_copy_word_size`

- hash: 5fd392d314
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.** Size of one LDR/STR with that offset, 0 if it does not encode.
**Needs.** none beyond the types.
**Checked by.** NOTHING needed (a wrong size only mis-estimates the choice).
**Tried.**  Rework (Opus, 2026-12-10): out/b3.c ran 6 of 6 lines: a local struct filled by a call, then copied out through a pointer (`*d = l`, `d[1] = l`, `d[-1] = l`, 3 and 4 words) reaches codegen batched (frame-slot loads are not moved by ra:load_sink, which only sinks pointer loads), so tcc_gen_machine_reg_block_copy takes it as `ldmia sp` / `stmia` and sizes the plain accesses here: same at every level. Verification (Opus, 2026-12-09): b2.c (pointer-to-pointer copies) missed: ra:load_sink moves the first word's load to its store, so the batch is broken. **Open.** nothing.

## `block_copy_free_at`

- hash: 227406975b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The registers the allocator reports free at instruction idx, outside excl, collected until it returns none.

**Needs.**
1. The allocator's "free" holds for the whole instruction, including values dying or born at idx.

**Checked by.**
1. tcc_ls_find_free_scratch_reg (outside this group); the loop stops on a repeated or out-of-range register (line 4954).

**Tried.**  (Sonnet) not reached. Verification (Opus): b1.c (same-base word moves `p[0] = p[2]; ...`, `p[9] = p[1]; ...`) ran 7 of 7 lines, judged same.

**Open.**  Semantics of "free at idx" (live-in vs live-out) not examined.

## `interleaved_copy_word`

- hash: aded07c5c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.** One LDR/STR with the sign of the offset folded into puw; size 0 if unencodable.
**Needs.** none beyond the types.
**Checked by.** NOTHING needed.
**Tried.** nothing. Verification (Opus): b1.c ran 5 of 5 lines, same. **Open.** nothing.

## `interleaved_copy_pairs`

- hash: 06d9e1181f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sizes/emits the copy as LDRD/STRD pairs through ra/rb with a lone last word as LDR/STR.

**Needs.**
1. ra != rb, neither is base.
2. Offsets are word aligned (LDRD only needs 4) and in range.
3. Words do not overlap such that pairing changes the result.

**Checked by.**
1. caller: pa, pb distinct bits of freeset, base excluded (5097-5122).
2. caller line 5095; th_ldrd_imm range check (`size 0`, line 4992).
3. codegen.c: ir_codegen_scan_interleaved_word_copy (outside this group).

**Tried.**  (Sonnet) not reached (a5.c missed). Verification (Opus): b1.c ran 17 of 18 lines (LDRD/STRD plans emitted), same.

**Open.**  Open report byval-stack-struct-ldrd-packed-source.md concerns an alignment case in another function, not this one.

## `interleaved_copy_chunks`

- hash: 4d3369cd7e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sizes/emits the copy as LDM/STM chunks through regs[0..k), or -1.

**Needs.**
1. The LDM base is in the list, or is `base` itself with offset 0 (wide, no writeback); the STM base rb is not in the list.
2. Narrow forms only with all registers low.
3. Each chunk has at least two words; adds encode.

**Checked by.**
1. lines 5032-5046 and caller's rb exclusion; base excluded from regs by the caller.
2. lines 5027-5028, 5042, 5054.
3. lines 5020, 5040, 5051.

**Tried.**  (Sonnet) not reached. Verification (Opus): b1.c ran 34 of 46 lines (sizing only; the emit path 5060-5065 did not run), same.

**Open.**  Offset-0 chunk with base in the list is impossible only because the caller excludes base.

## `interleaved_copy_better`

- hash: 08d99875ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.** Cost comparison of two plans. **Needs.** none beyond the types. **Checked by.** NOTHING needed (only affects choice). **Tried.** nothing. Verification (Opus): b1.c ran 6 of 6 lines, same. **Open.** nothing.

## `tcc_gen_machine_interleaved_word_copy`

- hash: 3002eec238
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces a proven overlap-free word-at-a-time copy by LDRD/STRD or LDM/STM through the run's registers plus those free at both ends, or returns 0 having emitted nothing.

**Needs.**
1. The registers chosen are not live anywhere inside the run.
2. base is not among them and not SP/PC.
3. No store in the run lands on a later-read word.
4. A plan beats the plain copy.

**Checked by.**
1. lines 5098-5099 (word_regs plus free at start and end).
2. lines 5095, 5097.
3. codegen.c: ir_codegen_scan_interleaved_word_copy.
4. lines 5137-5138.

**Tried.**  (Sonnet) a5.c "missed" (no function ran). Verification (Opus): b1.c ran 36 of 43 lines, judged same (b1.c: an overlapping move down, a disjoint move up, a struct element copy).

**Open.**  Liveness at both ends is assumed to imply free inside.

## `tcc_gen_machine_spill_block_copy`

- hash: 06a47c3791
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies nwords 4-byte words from spill slot src_spill_off to dst_spill_off with LDM/STM in chunks of up to 4 scratch registers, then LDR/STR for the tail.

**Needs.**  1. src and dst ranges do not overlap (chunked load-then-store differs from pairwise order).
2. Both slot addresses are 4-byte aligned (LDM/STM).
3. Scratch registers r_src, r_dst, data regs are distinct and not live (saved/restored by get_scratch_reg_with_save).
4. Saving a scratch does not shift the SP-relative offsets used by tcc_machine_addr_of_stack_slot.
5. The tail loop has remaining < ndata <= 4.

**Checked by.**  1. caller codegen.c (apart test before calling), 5174 loop; 2. spill slots are word-aligned (frame layout); 3. 5150, 5163, 5166 exclude masks; 4. NOTHING in this function (get_scratch_reg_with_save not read); 5. 5174 loop condition.

**Tried.**  p9.c (struct of 10 ints copied repeatedly under register pressure, judge: same, 37 of 40 lines ran). Item 4 not attacked with a program; the 5192-5194 advance path did not run.

**Open.**  Item 4 (scratch save via push while SP-relative addresses are computed) was not examined; the non-LDM tail with remaining>1 did not run.

## `tcc_gen_machine_trap_mop`

- hash: a0dacc592a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits UDF #0xfe.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/p10.c (`chk`: __builtin_trap on a path not taken): judge `same`, 3 of 3 lines ran.

**Open.**  nothing

## `tcc_gen_machine_nl_setjmp_mop`

- hash: a7aac374e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Saves r4-r11, SP and a Thumb-bit resume address into a 40-byte buffer, sets dest to 0, and makes the resume label (dest=1) reachable by nl_longjmp.

**Needs.**  1. buf_reg stays valid (not IP, not clobbered) until the last STR at 5450.
2. dest_reg differs from buf_reg.
3. The ADR distance equals the real distance to the resume label: exactly 16 bytes of code between ADR and label.
4. The two STR to buf are emitted, not elided by the STR cache.
5. Locals kept in r4-r11 at the goto are valid after resume (they are restored to setjmp-time values).

**Checked by.**  1. mach_ensure_in_reg (register allocator never hands out IP: not verified here); 2. NOTHING visible in this function (mach_get_dest_reg called with excl 0 after buf_reg allocated; relies on scratch tracking); 3. 5441 reserve plus 5458 ICE check; 4. NOTHING for elision (ICE at 5458 would catch the size change); 5. NOTHING here, caller/frontend must keep such functions' locals in memory.

**Tried.**  p2.c and p5.c (nested function goto out of loops with live counters and calls, hosts: gcc output stated; judge: same, 32 of 35 lines). No difference at any level.

**Open.**  MACH_OP_NONE branch 5413-5414 and the ICE 5459 did not run. Items 1, 2 not attacked with a case where buf or dest lives in a scratch.

## `tcc_gen_machine_longjmp_mop`

- hash: 0cd2b558fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits __builtin_longjmp: reads resume address, SP and save-area pointer from buf and restores r4-r11, SP, then BX.

**Needs.**  1. buf layout matches the setjmp that filled it (buf[1], buf[2], buf[3]=&save_area).
2. buf_reg is moved to IP before r0-r2 are loaded, so loading r0-r2 does not destroy it.
3. r2 (save area) is not clobbered before the last restore load.
4. Thumb bit of the resume address is set.

**Checked by.**  1. NOTHING here (comment only; the setjmp side is another function that was not in this group); 2. 5491; 3. r2 is only read as base, loads go to r4-r11; 4. setjmp side.

**Tried.**  out/p10.c (`run`/`jump`: __builtin_setjmp in run, __builtin_longjmp from a callee after 3 calls, volatile counter read after the jump): judge `same`, 21 of 22 lines ran (not 5484).

**Open.**  Line 5484 did not run; a buf held in a scratch register not attacked.

## `tcc_gen_machine_builtin_apply_args_mop`

- hash: 29665db855
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes the address of the apply_args block (frame slot apply_args_offset) into dest.

**Needs.**  1. tcc_state->apply_args_offset is the slot reserved for this function.
2. The block holds r0-r3 as saved by the prologue.

**Checked by.**  1. frame layout at the prologue (not read); 2. prologue.

**Tried.**  p3.c, p6.c, p7.c, p8.c (builtin_apply_args then apply, loops, calls through wrappers): same, 8 of 8 lines ran.

**Open.**  Stack-argument part of the block ([+0]) is not attacked; documented as register-only.

## `tcc_gen_machine_return_address_mop`

- hash: f11de391b7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads the saved LR word of the current function (just below the argument base) into dest.

**Needs.**  1. Prologue always pushes LR at the word just below the args base (force_lr_save).
2. Offset accounts for the vararg register save.
3. Base register (FP or SP) has the frame assumed by param_frame_offset.

**Checked by.**  1. force_lr_save in prologue (not read); 2. 5659 vararg_push_size; 3. 5660.

**Tried.**  p4.c (variadic and non-variadic callees, check address lies in the caller): same, 10 of 10 lines ran.

**Open.**  Split-struct first parameter and functions with dynamic stack adjustment (alloca/VLA with no frame pointer) not tried.

## `tcc_gen_machine_builtin_apply_mop`

- hash: 4f9d4db4ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reloads r0-r3 from the args block, calls fn via BLX IP, moves r0 into dest.

**Needs.**  1. args pointer lives outside r0-r3/IP when the loads start.
2. fn is in IP before the loads.
3. Values live across the call are not in caller-saved registers.
4. dest_reg set after the call does not alias scratch needed.

**Checked by.**  1. 5684-5690 relocation; 2. 5694-5698 with fn excluded from args_reg; 3. register allocator treats the op as a call (not verified here); 4. 5712 after the call.

**Tried.**  p3, p6, p7, p8: args in r0 (fwd2) and fn in r0 (fwd), live values across call in loop: same. 5715 and 5687-5689 ran in p7 variants (lines of p6 not; p7 covers 22 of 22).

**Open.**  Stack arguments (size operand) ignored by design; a case where fn and args are both in clobbered registers (swapped r0/r1) was only covered by fwd/fwd2.

## `tcc_gen_machine_backpatch_jump`

- hash: ce8636f6d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards to th_patch_call(address, offset), patching the branch at address to target offset.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  th_patch_call itself is outside this group.

## `tcc_get_type_size`

- hash: a6560bd272
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns byte size for scalar basic types (long double as 8), 0 for anything else.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/p10.c (`mix`: float/double arithmetic and int, long long, short, char conversions through the softcalls): judge `same`, 14 of 18 lines ran.

**Open.**  Callers use only the 4 vs 8 distinction for float/double conversions; pointers/structs return 0.

## `tcc_gen_machine_func_parameter_mop`

- hash: 6275198561
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a call site and marks the parameter index as present in its argument list (no-op for FUNCPARAMVOID and during dry run).

**Needs.**  1. param_index is non-negative and within the packed field.
2. The list grows to hold param_index+1 entries with new slots initialised.
3. Dry run does not modify the list.

**Checked by.**  1. TCCIR_DECODE_PARAM_IDX; 2. 5935-5952; 3. 5928.

**Tried.**  p1.c and the others hit this function (20 of 23 lines); no difference. Capacity-growth line 5942 never ran.

**Open.**  Growth path with new_cap < new_count not run (needs more than 8 arguments in a call).

## `vfp_arg_is_composite`

- hash: 1cd4cac3a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: true when argument i sits in VFP registers and is a struct or _Complex.
**Needs.**  none beyond the types.
**Checked by.**  n/a. **Tried.**  h1, h3, h5 (hard float) ran all lines. **Open.**  nothing.

## `vfp_composite_src_regs`

- hash: f100049b7f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the mask of core registers that composite VFP arguments still read after the stack arguments are placed (aggregate address, or a complex float's register pair).
**Needs.**
1. Every core register a later composite load reads is in the mask.
2. Registers are 0..15.
**Checked by.**  1: lines 1610 (r0) and 1612-1613 (r1 only for a complex held as a pair; a deref'd or struct operand has only r0). 2: the range tests at 1610 and 1612.
**Tried.**  h1/h3/h4/h5: composite HFA/complex args plus stack args and 64-bit stack args, all agree. Line 1613 (complex pair in two registers) never ran: complex float under hard float went through another shape in every program.
**Open.**  Line 1613 not reached; a SPILL/other-kind composite reads no core register at this point, not checked further.

## `emit_vfp_double_arg`

- hash: 70b1921258
- status: draft
- report: hardfloat-indirect-variadic-call-uses-vfp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Moves one double argument (GPR pair, memory, or pointer to it) into its d register.
**Needs.**
1. A deref'd double is loaded through its pointer before the halves are read.
2. The temporaries do not collide with registers of arguments not yet placed (gpr_excl_all).
3. The two halves go in different registers (rhi excludes rlo).
**Checked by.**  1: mach_resolve_deref_64 (1695). 2: excl/gpr_excl_all passed at 1695, 1700, 1701. 3: line 1701.
**Tried.**  h3, h4 (va_arg doubles, double args with GPR/stack args mixed): agree, 14 of 14 lines ran.
**Open.**  A caller's gpr_excl_all completeness (caller is outside the group).

## `call_target_arg_reg`

- hash: 8130d3e6e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For an indirect target held in reg that is also passed as a 32-bit register argument, returns the argument register that will hold it (reg itself if identity), else -1.
**Needs.**
1. Only an argument that is exactly the same 32-bit value (plain register, not deref/64-bit/complex/struct) qualifies.
2. The returned register really holds the target when the call is made (no later move overwrites it).
**Checked by.**  1: lines 1847-1851. 2: NOTHING here; the caller (3294-3297) guarantees by condition r0<=3 or tail call, and the move scheduling is outside the group.
**Tried.**  p2, h2: `v(n, v)`, `v(a,b,c,v!=0..)` shapes ran 10 of 15 lines (not 1848, 1852-1855; s6 did not run the function) (the arg-reg-found path never ran: the argument was not the target itself in my programs). Agree.
**Open.**  Lines 1852-1855 not reached; whether two arguments equal to the target with different registers and a clobbering move is correct.

## `presave_stack_args_from_arg_regs`

- hash: cc80e6feba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores every scalar stack argument that lives in R0-R3 (or whose 64-bit pair has a half there) to its stack slot before the register shuffle.
**Needs.**
1. A stack-only scalar source in R0-R3 is stored before any register move overwrites it, and place_stack_arg_* then skips it.
2. A REG_STACK argument is not a scalar (else the code would write both halves to the stack part).
3. r0 of a 32-bit REG operand is a valid hardware register.
**Checked by.**  1: lines 1883-1890, 1895-1898; matching skips at 1346 and 1461 and in call_live_regs 1952-1956. 2: AAPCS 8-alignment keeps a 64-bit scalar from being split between r3 and the stack; complex/struct are skipped at 1871. 3: NOTHING (mop->kind is REG at 1873; r0 is not range-tested at 1895), but a REG operand always has a register.
**Tried.**  p2, h3, h5, s6: 64-bit stack args in R0:R1/R2:R3 (t, t3) and 32-bit ones in R0-R3: agree. Lines 1881-1889 ran in p2, h2, h3 and s6 (22 of 23 lines); h1, h4, h5 did not reach them.
**Open.**  A 64-bit pair with r1 in R0-R3 and r0 above (not producible by the allocator as far as I know).

## `is_simple_imm_stack_arg`

- hash: 94c0f186ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: true for a plain 32-bit immediate bound for the stack.
**Needs.**  none beyond the types.
**Checked by.**  n/a. **Tried.**  all programs ran 3 of 3 lines. **Open.**  nothing.

## `stack_imm_arg_cmp`

- hash: 51699983da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: qsort order by 4 KB window, then value, then offset; a strict total order.
**Needs.**  none beyond the types (offsets are non-negative, so `& ~0xFFF` windows order correctly).
**Checked by.**  n/a. **Tried.**  out/v_win.c (verifier): a 4400-byte byval struct followed by four 32-bit immediates (two equal), so the immediates sit past offset 4092 and take the grouped path: same, 9 of 11 lines ran (not 1919, 1924). **Open.**  nothing.

## `call_live_regs`

- hash: d9919cef96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the subset of R0-R3, R12, LR that still hold something the call setup reads after stack argument arg_index is placed, so a block copy may use the others freely.
**Needs.**
1. Every register read later is in the set: pending register-argument sources, later stack-argument sources, the call target, protected regs.
2. A register of an already-placed stack arg, or a presaved scalar, may be omitted.
3. Struct/deref sources in R0-R3 still count as live (they are not presaved).
**Checked by.**  1: loop 1940-1961 with scratch_global_exclude | call_target_regs. 2: skip at 1945-1947 and 1952-1956. 3: the skip at 1952 requires !needs_deref, non-struct, non-complex.
**Tried.**  h1, h5: big byval struct stack args (>= memcpy threshold) with live register args, VFP composite and 32-bit stack args: agree. Lines 1954-1956 (64-bit r1 in R0-R3 condition) did not run.
**Open.**  The 64-bit-in-R0-R3 skip (1954-1955) not exercised together with a large struct copy; the second operand of a REG_STACK arg whose source is a complex pair (r1) is covered by 1959.

## `place_one_stack_arg`

- hash: 4a5c972fe8
- status: draft
- report: byval-stack-struct-ldrd-packed-source.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the store(s) of one non-simple-immediate stack argument by kind: complex pair in registers, complex immediate, struct block copy, 64-bit, or 32-bit.
**Needs.**
1. A complex pair is stored word by word from its two registers, only the words that land on the stack.
2. A complex immediate words are taken at the right index (words in regs skipped).
3. Struct source alignment is passed so LDRD is only used when aligned.
4. The scratch for immediates is not a register still needed (find_call_scratch with arg_move_dst_mask).
**Checked by.**  1: lines 1977-1986 (reg_idx < 2). 2: 1992-2001. 3: 2009-2017 (type alignment only: the known open report covers the packed-member source). 4: find_call_scratch exclude via scratch_global_exclude (caller 3417-3421) and arg_move_dst_mask.
**Tried.**  h1, h5, s6: struct, 64-bit, 32-bit paths agree. Complex-register-pair and complex-immediate branches (1976-2001) were never reached; hard float passes complex float in VFP, so they need soft float with a complex argument spilled to stack, not attempted.
**Open.**  1976-2001 not reached.

## `place_stack_arguments_inline`

- hash: a7f8a36d6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits every stack argument in order, caching a repeated simple immediate in its scratch register.
**Needs.**
1. The cache (cached_imm_reg/val) is valid only while the scratch register still holds the value: no other emitted code in between touches it.
2. The cache is dropped before any non-immediate placement.
**Checked by.**  1: cache is reset at 2058 before place_one_stack_arg; between two simple immediates only load/store_word_to_stack run, whose large-offset fallback uses a push/pop-saved scratch that excludes src_reg (661-667). 2: line 2058.
**Tried.**  all programs (22 of 22 lines): equal and different immediates, mixed with register args: agree.
**Open.**  A store with large offset between two equal immediates when the scratch picked by get_scratch_reg_with_save is `scr` itself is excluded via (1u<<src_reg); not tested beyond that.

## `mach_callee_is_aeabi`

- hash: 7d504adebc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: true when the callee is a symbol named __aeabi_*.
**Needs.**  none beyond the types.
**Checked by.**  n/a. **Tried.**  ran 2 of 2. **Open.**  A user function with a `__aeabi_` name is treated as soft-float helper (reserved namespace).

## `thumb_callee_assumed_local`

- hash: b1a5ab5f30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when a call to sym may be assumed to bind inside the module so R9 survives it (module_local_calls, a function or asm symbol, not weak or dllimport, not in the import set).
**Needs.**
1. A function bound by the PLT or provided by a shared library is not assumed local.
2. Weak and dllimport symbols are excluded.
3. The link name (asm label) is the one looked up.
**Checked by.**  1: tcc_yaff_import_set_has (2273), with the link-time rejection described in the comment as backstop. 2: line 2270. 3: line 2273.
**Tried.**  did not run in the judge: it needs text_and_data_separation and module_local_calls, and the judge's -fno-pic turns separation off; out/v_sep.c (verifier, `#pragma comment(option, "-mpic-data-is-text-relative")`) still stopped at thumb_sym_in_this_module's first test.
**Open.**  unreachable: both callers (arm-thumb-call.c:2287 thumb_callee_needs_local_call_marker, :2341 thumb_sym_in_this_module) first return 0 when the backend's `text_and_data_separation` is 0. Under the judge it is 0: the harness compiles with -fno-pic (tests/ir_tests/qemu/mps2-an505/Makefile:133, libtcc.c:5053); `// flags:` takes no -m option (review_pipeline.py FLAG_OK); a `#pragma comment(option, "-mpic-data-is-text-relative")` sets only s->text_and_data_separation (libtcc.c:5155) after arm_init copied it to the global at the compile's start (state.c:245 -> arm-thumb-gen.c:3478), which out/v_sep.c showed; x86_64-tcc does not build this file. The mode it serves is R9-relative PIC that only the YasOS loader backs (Makefile:124-131), a build the judge refuses by design. Not examined by a run: a `sym` with s->c <= 0 is not guarded here.

## `thumb_callee_needs_local_call_marker`

- hash: dedd721145
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an undefined, non-static callee is assumed local and needs an R_ARM_YASOS_LOCAL_CALL marker for the linker to verify.
**Needs.**
1. Static, defined, field and null symbols give 0.
2. Agrees with thumb_sym_in_this_module on what counts as module-local.
**Checked by.**  1: lines 2280-2286. 2: both end in thumb_callee_assumed_local, but sym_in_this_module also returns 1 for a static function and for libc helpers (marker 0 for static; helpers go through the libtcc1 symbol instead).
**Tried.**  ran 3 of 9 lines (default option off). **Open.**  marker lines 2282-2287 not reached.

## `thumb_local_libc_helper`

- hash: 1baf58937a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a direct call to memcpy/memset/memcmp onto the libtcc1 helper symbol when the TU does not define it and libtcc1 has the helper, else NULL.
**Needs.**
1. The helper has the same contract as the libc function (return value, argument order).
2. Not applied when the TU defines the function, is weak, static, or under -nostdlib.
3. Calls whose libc symbol is overridden by an asm label are looked up by that name.
**Checked by.**  1: comment says __aeabi_memcpy returns dest, __tcc_memset/memcmp have same contract (arm_mem.S, not read). 2: lines 2308-2314. 3: line 2315.
**Tried.**  not reached (needs module_local_calls and libtcc1 in paths). **Open.**  Contract equivalence of __tcc_memset's return value; `__aeabi_memset` argument order is not used here.

## `thumb_sym_in_this_module`

- hash: ae727bdcd4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a call to sym stays inside this module (so R9 is kept): libc helper rewrite, static function, assumed-local undefined symbol, or a defined STT_FUNC symbol in an executable section.
**Needs.**
1. An ABS, data or non-executable-section symbol does not qualify.
2. A forward-referenced external function is only local when assumed_local says so.
3. Result is the same in the dry run and the real pass.
**Checked by.**  1: 2342-2347. 2: 2340-2341. 3: NOTHING here (comment in thumb_callee_assumed_local argues it; symbols read UNDEF or defined consistently).
**Tried.**  out/v_sep.c (verifier: static forward-declared callee, external callee, memset): same, 3 of 18 lines ran, the early return of line 2327-2328 (text_and_data_separation is off under the judge's -fno-pic); lines 2329-2347 not reached. **Open.**  Dry-run/real-pass symmetry for a symbol defined between passes is argued only by the comment.

## `tcc_gen_machine_cbz_jump_mop`

- hash: 414d9f039f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits a 16-bit CBZ/CBNZ on rn with offset 0 (patched later) and returns 2.

**Needs.**  1. rn is r0-r7 and the 16-bit CBZ encoding exists.
2. The target is forward and within 126 bytes at final layout (the dry-run estimate holds).
3. No IT block is pending and flags are not needed after (CBZ leaves flags untouched, but the removed CMP's flags must have no other reader).

**Checked by.**  1. codegen.c CMP case: r0 <= 7 test; ot_check on th_cbz.
2. NOTHING in this function; the caller guarantees it via ir_codegen_cbz_form (distance and alignment).
3. NOTHING here; ir_codegen_cbz_form in the caller.

**Tried.**  a1.c (while loop on n != 0, same: the function ran, output equal at all levels).

**Open.**  The distance logic is in ir_codegen_cbz_form (not read); literal-pool flush between CBZ and target not examined.

## `emit_frame_top`

- hash: 747f83bd8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  reg = FP + allocated_stack_size (the frame top that is the static chain).

**Needs.**  1. allocated_stack_size is final when emitted.
2. reg is not FP-clobbering and free.
3. Large sizes take the load_full_const path without clobbering reg before use.

**Checked by.**  1. NOTHING here; same value is used by fp_adjust_local_offset.
2. callers pass the chain reg or a scratch.
3. Line 4015-4016: reg holds the constant, then adds FP.

**Tried.**  a4.c (6000-byte frame: the split-constant path ran, output equal).

**Open.**  The allocated_stack_size == 0 path was not run.

## `tcc_gen_machine_frame_top_offset`

- hash: fad552223b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns allocated_stack_size.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  g1.c (`// flags: -g`; a fixed 64-byte frame without frame pointer and a VLA function with r7): `same`, 2 of 2 lines ran. The run does not read the DWARF; by hand (objdump --dwarf=info, -O1): sumbuf frame base DW_OP_breg13 64 with buf at fbreg -64 (= sp+0 after `sub sp,#64`, right), vla frame base DW_OP_breg7 16.

**Open.**  The value only feeds DWARF, which no judged run checks. Seen by hand, not this function: in g1.o the register-allocated locals i and s of sumbuf get DW_OP_fbreg -64 (buf's slot), and i and s of vla share fbreg -12 (tccdbg's location of non-stack locals; not judged).

## `tcc_gen_machine_set_chain`

- hash: e13f864c03
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the pending chain level.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  a5.c (direct calls to nested functions; verifier-added): ran, same.

**Open.**  nothing

## `tcc_gen_machine_chain_reset`

- hash: 3761516198
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears the pending chain level to -1.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `emit_chain_level`

- hash: 0e848302ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  reg = static chain at `level`: frame top for 0, else R10 walked level-1 frames via the saved chain at top-4.

**Needs.**  1. At level > 0 the function has an incoming chain in R10 (has_static_chain).
2. R10 has not been clobbered by an earlier call (restore_chain).
3. The walk loads use reg as the base and do not clobber flags.

**Checked by.**  1. NOTHING here; the frontend only emits levels for nested functions.
2. tcc_gen_machine_restore_chain after calls.
3. load_from_base flag-safe by assumption (not read).

**Tried.**  a2.c: three nested levels called via trampolines, same; only the level 0 path ran there (4056-4060 not run). a5.c (verifier-added: l3 calls l1 directly, l2 calls l1): level > 0 and the walk loop 4059-4060 ran, same; 4058 (reg != R10) not run.

**Open.**  The walk loop ran in a5.c only (level 2); deeper levels and reg != R10 (trampoline chain word at level > 0) not tried.

## `tcc_gen_machine_flush_chain`

- hash: 85d9e0fab1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes the pending chain into R10 just before the call branch and clears it.

**Needs.**  1. It runs after the argument registers are set and before the branch.
2. emit_chain_level does not clobber argument registers r0-r3.

**Checked by.**  1. arm-thumb-call.c:3505 caller.
2. NOTHING here; when reg == R10 only R10 and the walk loads are emitted.

**Tried.**  a2.c (same; no chain pending there, 4069 not run). a5.c (verifier-added, direct nested calls): 4069 ran, same.

**Open.**  Walk loads use R10 itself as base: no argument register involved.

## `tcc_gen_machine_restore_chain`

- hash: 03123152a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reloads R10 from the chain save slot at frame offset -4.

**Needs.**  1. The prologue saved R10 at frame offset -4.
2. The scratch (rr) does not alias R10 or FP.

**Checked by.**  1. arm-thumb-frame.c:537-542.
2. Line 4083: exclude mask (1<<chain_reg)|(1<<R_FP).

**Tried.**  a2.c (same).

**Open.**  Large-offset fallback (4083-4086) not run.

## `tcc_gen_machine_init_trampoline_mop`

- hash: a31cfe3e63
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes a 16-byte trampoline (ldr r10; ldr pc; chain; target) into a frame block and returns block|1.

**Needs.**  1. The block is 16 bytes, 4-aligned in the frame.
2. The scratch word.reg is not the block register.
3. emit_chain_level with word.reg does not clobber block.
4. DSB/ISB complete before use.

**Checked by.**  1. IR frame-slot allocation (not read).
2. Line 4115 excludes block.
3. emit_chain_level only writes reg.
4. Lines 4126-4127.

**Tried.**  a2.c and a4.c (trampoline called through a pointer, same).

**Open.**  Alignment of the block unchecked (needs 4 only for ldr [pc]); known reports unrelated.

## `tcc_gen_machine_end_instruction`

- hash: b17b3959a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Restores pushed scratch registers at end of each IR instruction.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `vla_outgoing_reserve`

- hash: 425901d14c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns call_outgoing_size rounded up to 8, or 0.

**Needs.**  1. call_outgoing_size is final for the function when VLA_ALLOC runs.

**Checked by.**  1. NOTHING here: the value could grow after an earlier VLA_ALLOC was emitted, but the dry run records it first.

**Tried.**  a4.c (VLA in a loop with memset call, same).

**Open.**  Whether call_outgoing_size is complete in the dry run is not verified.

## `reg_value_dies_here`

- hash: d37777b1e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether the interval held in reg ends at or before the current instruction.

**Needs.**  1. tcc_ls_find_int_reg_holder finds the right interval (64-bit pairs and addrtaken are skipped, so answer is 0 = safe).
2. A missing holder answers 0 (safe).

**Checked by.**  1. returns 0 for no holder, so the only unsafe answer is a wrong 'end'.
2. line 4177 holder >= 0.

**Tried.**  a6.c (verifier-added: int VLA, alloca(n) with n used after, alloca(m) with m used after): ran (5 of 6 lines; 4175 no-IR path not run), same.

**Open.**  Only one caller (VLA_ALLOC); the case where size is a param live after the alloca not run.

## `select_can_inline`

- hash: 7b61000314
- status: draft
- report: select-equal-slot-arms-drops-second-it-load.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether a MachineOperand can be materialized by one instruction inside an IT block.

**Needs.**  1. Answer 1 only if select_emit_inline emits exactly one instruction.
2. IMM: a value needing movw+movt or a literal pool would be more than one.

**Checked by.**  1. cases; line 4333 returns 1 for any IMM.
2. NOTHING: select_emit_inline falls to load_full_const (4375) for imm not encodable, which may emit several instructions or flush a pool inside the IT.

**Tried.**  a1.c: only the REG case ran (4334-4335); a3.c did not reach this function. No program ran the IMM, SYMBOL, SPILL or FRAME_ADDR cases.

**Open.**  IMM with an unencodable constant (e.g. 0x12345678) in a SELECT arm not run: see Open. Known: select-equal-slot-arms-drops-second-it-load.md is in the neighbouring caller.

## `select_emit_inline`

- hash: 0f4aeec23c
- status: draft
- report: select-equal-slot-arms-drops-second-it-load.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits one materialization of op into reg, as an IT-block instruction.

**Needs.**  1. select_can_inline returned 1.
2. Exactly one instruction is emitted per op (IT mask length).
3. No literal-pool flush is emitted in the IT.
4. The emitted instruction does not set flags.

**Checked by.**  1. caller.
2. NOTHING for IMM non-encodable (load_full_const) and SPILL/FRAME_ADDR with large offsets (addr_of_stack_slot may use movw+add).
3. NOTHING (pool_flush_it_pending is handled in ot).
4. FLAGS_BEHAVIOUR_NOT_IMPORTANT in the 16-bit mov, flags_safe elsewhere.

**Tried.**  a1.c: only the REG case ran (6 of 28 lines; IMM case 4363-4376 not run); a3.c did not reach this function.

**Open.**  Large IMM (needs movw/movt) and a frame address beyond the add-imm range inside a SELECT arm; not run (budget); worth a program.

## `tcc_gen_machine_can_predicate_alu`

- hash: 7aa0927d50
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Says 1 only for 32-bit `dest = 0 - src2` with non-deref dest.

**Needs.**  1. op is SUB with src1 imm 0.
2. Neither side is 64-bit.
3. dest is a register (otherwise garbage written back when the condition is false).

**Checked by.**  1. lines 4528-4531.
2. line 4532.
3. The matcher (if_convert.c match_predicated_select) requires mdst.kind == MACH_OP_REG and else == dest register; line 4532 rejects needs_deref only.

**Tried.**  a3.c: abs, conditional negate, 64-bit result; same at all levels.

**Open.**  dest in a spill slot is excluded by the IR matcher, not by this function; a later caller without the matcher would miscompile.

## `build_reg_move_32bit`

- hash: 994503cde3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends to the argument-move list the move that puts one 32-bit scalar argument into its core register (REG copy, immediate/symbol-address load, frame or parameter address, or a generic MOP load at emit time) and marks the register in registers_map.

**Needs.**
1. Every value that must be loaded from memory (needs_deref, SPILL, lvalue param) becomes a MOP load, never the address; every address-of (FRAME_ADDR, symbol without deref, `&param`) becomes an address move, never a load.
2. PARAM_STACK address-of is told from a value read: only a non-lval, non-llocal local with no needs_deref gets the address.
3. A REG operand already in base_reg emits nothing, and registers_map still marks it (line 865).
4. The sym/addend pair of a SYMBOL operand reaches the IMM move whole (addend as uint32).
5. A 32-bit IMM value is not truncated wrongly (val cast to uint32).
6. The emitted moves do not clobber each other's source registers (REG/MOP read set), which the scheduler, not this function, ensures.
7. base_reg stays below r4 (loc->reg_base in range), so `1 << base_reg` is valid.

**Checked by.**
1. arm-thumb-call.c:799-802, 814-815, 822-825, 836, 856-861 (each kind tests needs_deref or builds a MOP).
2. arm-thumb-call.c:848.
3. arm-thumb-call.c:804 and 865.
4. arm-thumb-call.c:830-831.
5. arm-thumb-call.c:818 (no check that val fits 32 bits; the caller gives 32-bit scalars).
6. arm-thumb-call.c: arg_move_read_set / arg_move_write_set and the scheduler (not read in depth).
7. NOTHING (ABI layout in the caller, not checked here).

**Tried.**
- 7: nothing run beyond calls with 1-6 register args.
- 1,2: a1.c, b1.c, b2.c (struct param split across regs and stack, `s = f(s)`, `&param` args, `&local` args with a 600-byte frame): same; line 850 ran in b1/b2.
- 1,4: a2.c, c1.c (global, static, volatile global, array element value and address as args beside register moves): same; line 825 (SYMBOL with needs_deref, MOP load) ran in a2.c (not in c1.c); line 815 did not run (verifier's correction from the judge verdicts).
- b3.c: frame-address and volatile local as args: same.

**Open.**  Line 815 (absolute-address lvalue passed to a call) never ran: an MMIO address cannot be run under the judge. Line 825 (SYMBOL with needs_deref) ran only in a2.c. Line 802/861 and the REG+deref path ran only in a few programs. The emit side (thumb_emit_arg_move, scheduler) was only skimmed. No new bug found.

## `build_register_arg_moves`

- hash: 9fd66799bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For each argument placed in r0-r3 (REG or REG_STACK), appends to reg_moves the move (REG, IMM, IMM64, MOP, STRUCT, LOCAL_ADDR) that puts it in its ABI register, marks the registers in registers_map, and returns the move count.

**Needs.**
1. reg_moves[8] cannot overflow: each argument appends at most 2 moves, and at most 4 registers are used.
2. The kind of move matches the operand: needs_deref gives a load, not a register copy, an immediate or an address.
3. A 64-bit value moves as a pair (r0 to base, r1 to base+1) and the pair is complete (both halves are hardware registers, or the generic path is used).
4. A complex value held in a register pair moves as a value, not as a struct address; the move count follows loc->reg_count.
5. A struct argument passes the right word count and source alignment (STRUCT move), and words > 4 are not silently dropped.
6. Every destination register is recorded in call_site->registers_map, so later code does not clobber it.
7. The order of the moves does not matter, because the moves overlap (a source register is another argument's destination). The caller or the emitter must sequence them as a parallel move.
8. REG_STACK: only the register part is moved here, and the stack part is stored elsewhere.

**Checked by.**
1. NOTHING in this function. The loop bound is loc->reg_count from the ABI layout (arm-thumb-call.c:3349: caller, reg_moves[8]).
2. 799, 814, 822, 848 (32-bit); 763, 772 (64-bit, otherwise generic MOP at 782); 1542, 1554 (complex).
3. 763 (hw-reg test on both halves), 1578 (ICE if fewer than 2 registers).
4. 1542, 1545, 1548 (words from loc->reg_count).
5. build_reg_move_struct 744 (words 1..4). Beyond 4 words nothing is emitted, and the registers_map line (754) still runs.
6. 1552, 1567, 755, 788, 865.
7. NOTHING in this function. It only appends, so it depends on the emitter that consumes reg_moves.
8. NOTHING here; relies on loc->kind and the stack code in the caller.

**Tried.**
- 1: no program overflowed reg_moves. Mixed int/64-bit/struct/complex args, 4 arguments plus 5-word structs (c2.c, b2.c).
- 7: swap, rotate and permute of 4 int args (b4.c t1/t2/t4), 64-bit swaps (a2.c t1), struct args and 64-bit args in mixed positions (a2.c, b2.c, c2.c). All same.
- 8: structs split across r0-r3 and stack (c2.c f/h) did not break it.
- 2: loads of 32-bit args from p[i], from volatile and global data, from packed members, and of a symbol address (a3.c, b3.c). All same.
- 4: a complex float argument built in a register at O1/O2 (b1.c, c1.c). Lines 1543-1552 never ran in any of 9 programs, so the complex-in-register path is unchecked.

**Open.**  Weak: lines 1543-1552 (complex value in a register pair) never ran, and 1579 (ICE) never ran. I could not find a program that puts a complex value in registers at an argument. Possibly the path is dead because complex values are always spilled. Move ordering (7) belongs to the emitter, which I did not read.

## `place_stack_arg_32bit`

- hash: 7803efc3fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits code that stores one 32-bit (non-struct, non-64-bit) call argument into its outgoing stack slot at SP+stack_offset, loading it first from a register, immediate, symbol or frame/spill slot.

**Needs.**
1. A REG source in R0-R3 that is skipped (line 1461) is stored to the stack by someone else, before the R0-R3 argument moves overwrite it.
2. A deref'd REG source (1470-1472) loads with the access width and signedness of the lvalue (byte/short), not a word.
3. The scratch register (find_call_scratch) is not the source/base register and not a live value or a not-yet-moved argument source.
4. The scratch picked from arg_move_dst_mask is overwritten by a later move, so clobbering it is harmless.
5. No SP change (scratch PUSH) happens between the SP-relative offset being computed and the store. The default path (1510-1513) calls mach_ensure_in_reg, which may PUSH a scratch, then stores at the unadjusted stack_offset.
6. IMM with needs_deref (1480-1481) reads the value at the absolute address with the right width.
7. SYMBOL: sym validated (1489); deref loads sym+addend with the right sign/magnitude (1494-1497); non-deref loads address+addend (1501).
8. Large stack_offset (out of STR-immediate range) is stored through a scratch that is not the source register (store_word_to_stack_keep).
9. DEFAULT kinds (SPILL, PARAM_STACK, FRAME_ADDR, CHAIN_REL) load the full value with the right width.
10. Scratch registers taken in the default path are released (mach_release_all) after the store, in LIFO order.

**Checked by.**
1. NOTHING in this function (line 1461 only returns). Caller place_one_stack_arg / pre-shuffle save in arm-thumb-call.c, not read.
2. 1471 (btype and is_unsigned passed to load_from_base).
3. 1470 excludes the source register; 1264-1316 find_call_scratch uses liveness, with R_FP, R9, the rodata anchor and the static chain reserved (1289-1291).
4. 1304-1312 (arg_move_dst_mask), ignoring whether a later stack arg reads that register.
5. NOTHING. Line 1512 passes the unadjusted stack_offset; store_word_to_stack_keep (665) adjusts only for its own scratch.
6. 1479-1481. Never ran.
7. 1489, 1497. 1501 never ran.
8. 661-667 (src_reg excluded, SP+4 when PUSHed).
9. mach_ensure_in_reg (arm-thumb-gen.c:551-690) passes btype and is_unsigned.
10. 1513.

**Tried.**
1. e1.c, e2.c, g0-g3.c: arguments passed straight through or permuted among r0-r3, deref'd pointers in r0-r3 as stack args, values live after the call. Same at every level.
2. a2.c, b3.c, f2.c, h1.c: unsigned char, short and signed char loaded through pointers, volatile globals and global arrays as stack args. Same.
3. d0-d2.c: 14 live locals and 12-arg calls with random mixes of spills, globals and pointer loads. Same.
5. a1.c, d0-d2.c, h1.c: the default path (1510-1514) ran in a1, a2, d0-d2 and h1 under register pressure, with no push seen to fail. No program that forced a PUSHed scratch there was found.
6. Not tried: the hosts cannot agree on a fixed absolute address.
7. f1.c, b1.c, f2.c: &G[i], strings, function pointers, static locals, global array loads with addends. Same. Line 1501 never ran (non-deref symbols seem to arrive as IMM or by another path).
8. c1.c: a call with 300 int arguments, so offsets above the STR-immediate range, with mixed sources. Same.

**Open.**  Not run in any program: 1476-1483 (IMM path, deref and non-deref) and 1501. Condition 5 (SP shift in the default path) is attacked but not guarded; I found no program showing it, so it may be dead because the caller reserves scratches. Condition 1 depends on the caller's pre-shuffle save, which I did not read. CHAIN_REL, PARAM_STACK and FRAME_ADDR sources were not targeted by name. Weak: much of the function ran, but only on easy inputs, and the IMM path never ran.

## `tcc_gen_machine_nl_longjmp_mop`

- hash: 2df93991fe
- status: draft
- report: nested-goto-from-depth2-nested-fn-label-undefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Emits the code of a non-local goto: computes the jmp_buf address (chain-relative or from an operand), reloads r4-r11, SP and branches (BX) to the saved resume address.

**Needs.**
1. buf address is in a register that survives the restores (copied to IP, which is not restored).
2. Chain-relative address = chain base +/- offset, also when the offset does not fit an immediate.
3. r0/r1 (resume, SP) are loaded before r4-r11 are overwritten; load offsets match nl_setjmp layout (0..28 regs, 32 SP, 36 resume).
4. The LDR/MOV elision caches (strldr cache, mov_equiv) do not drop a load or the IP copy.
5. Scratch pushes (spill of scratch regs) do not leave SP or buf_reg wrong before the SP restore.
6. A goto from any depth reaches this function with a buffer operand (front end must accept it).
7. Values of parent locals live in callee-saved regs at the goto are not stale after landing (caller side, not here).

**Checked by.**
1. 5586 (MOV IP,buf_reg)
2. 5551-5575 (sub/add imm, else load_full_const + reg add)
3. 5590-5603 in that order
4. NOTHING (cache keyed on IP after the MOV; reasoned, not proven)
5. 5611 only after BX (dead); SP is overwritten at 5606, so push/pop mismatches are harmless
6. NOTHING: depth-2 goto never gets here (new bug)
7. NOTHING in this function (nl_setjmp/decl.c:2883 claims spill)

**Tried.**
- out/a2.c, c1.c, c2.c: depth-1 gotos, loops, float/long long locals, 6000/9000-byte frames (large-offset path 5568-5571 ran in c2): same.
- out/b1.c, a1.c (depth 2/3 goto): compile error, see report.

**Open.**  Lines 5534, 5553-5554, 5582 (error, zero offset, non-chain operand) never ran: the non-chain path (5582) was not reached by any program; 5578 (chain depth>1 restore) unreachable because of the front-end bug. Element 4 not attacked with a program.

## `tcc_gen_machine_prefetch_mop`

- hash: 860ee5faed
- status: draft
- report: prefetch-stack-param-unsupported-operand.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Emits a PLD hint for the address operand of __builtin_prefetch (rw ignored), loading it into a scratch register when it is not already in one.

**Needs.**
1. Every operand kind the IR can hand in (REG, SPILL, IMM, SYMBOL, FRAME_ADDR, PARAM_STACK, ...) is handled, none ends in the error default.
2. The prefetched address is the pointer's value (for SPILL: the value stored in the slot, not the slot's address).
3. Scratch registers are saved and restored, so no live register changes.
4. FRAME_ADDR offset is correct while a scratch push has moved SP (offset computed before or after the push).
5. flags live across the PLD sequence are preserved (th_add_reg uses flags_safe).
6. Offsets out of encoding range (large frames, large constants) go through load_full_const.

**Checked by.**
1. NOTHING (default at 5294 errors; PARAM_STACK has no case)
2. NOTHING for SPILL (5238-5250 prefetches FP+offset itself); REG 5231 is right
3. 5241/5246, 5257/5260, 5266/5270, 5281/5286: scratch save/restore
4. NOTHING (5277 is computed before get_scratch_reg_with_save at 5281)
5. 5243, 5283: flags_safe()
6. 5242, 5258, 5268, 5282: load_full_const

**Tried.**
1. out/q2.c, q3.c, p5.c: stack-passed pointer parameter prefetched in a loop: tcc -O0 error "unsupported operand type" (new bug: prefetch-stack-param-unsupported-operand.md); verifier: -O1/-O2/-Os compile and print the right value (operand is REG there), so -O0 only
2. SPILL, never ran (5235-5250 uncovered in every program); the effect is only a wrong hint
4. p1.c, p6.c with large local arrays (FRAME_ADDR with offsets up to ~2400 bytes, global/static, constant addresses): same; a wrong hint is not observable
5. p6.c: same

**Open.**  SPILL case (5235-5253) and the default (5294) never reached through the judge except by the error program; IMM/SYMBOL/FRAME_ADDR ran only in p1/p6 where a wrong PLD target cannot change output. Other kinds (CHAIN_REL, VFP_REG) not tried. p2-p4 and q1 were "missed" (the operand is a REG at every level there).

## `tcc_gen_machine_reg_block_copy`

- hash: 40ae121a2a
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits one LDM and one STM (plus up to two ADD/SUB address computations) that copy 3..8 words from src_base+src_off to dst_base+dst_off through the caller's registers; returns 0 and emits nothing when it cannot encode or would not be smaller.

**Needs.**
1. Both addresses are 4-byte aligned (LDM/STM fault otherwise), the base address itself, not only the offset.
2. Every word register is a distinct core register, not SP/PC, in the 16-register range (a VFP number must not pass as a core one).
3. No word register is the destination base (the LDM would overwrite it before the STM).
4. The source address, when src_off != 0, is built in a word register (dead until the LDM overwrites it) and the add encodes.
5. The LDM form does not write back over a loaded base (narrow only with the base in the list; otherwise wide with W=0).
6. A computed destination register is free at the run's last instruction, is not in the list, is not dst_base/SP/PC, and the add encodes.
7. The STM keeps dst_base intact when dst_off == 0 (wide, W=0); writeback only on the computed scratch.
8. Every individual access of the run would encode (offset range), so the replaced loads/stores were valid.
9. Frame offsets are resolved against the frame register at emission time (SP bias from scratch pushes, params).
10. The adds do not clobber flags a later instruction reads.
11. Copy semantics of loads-then-stores (overlap) are preserved: all loads before all stores.
12. The words are not volatile, are 32-bit, and the run is not entered by a jump (caller scan).

**Checked by.**
1. NOTHING in this function (only `src_off & 3` / `dst_off & 3`, 4851). The caller ir_codegen_copy_word_access (codegen.c:3774) requires `align4` on a register base and no underalign_hint; for a symbol-based base the known report strcpy-block-copy-unaligned-source-symbol.md applies.
2. 4859 (range, SP, PC, duplicates); VFP register values: 4859 `r >= 16`.
3. 4868.
4. 4880-4884 (ra from the list, add size checked).
5. 4886 (`ldm_narrow` only when ra is in the list), 4888 wide otherwise.
6. 4902-4910 (excl mask, find_free at end_idx, PREG_NONE and excl rechecked, add size checked).
7. 4912-4914.
8. 4921-4924 (block_copy_word_size, 0 means return 0).
9. 4839-4848 (fp_adjust_local_offset at call time); no push happens between it and emission.
10. 4881/4907/4938+ use flags_safe().
11. codegen.c: ir_codegen_scan_batched_word_copy 3822-3862 (same order, loads before stores).
12. codegen.c: ir_codegen_copy_word_access 3747-3776.

**Tried.**
- out/b1.c, b2.c, a1.c, a2.c: 20/24/32-byte struct copies, packed members: never reach the function (mem_inline turns >=5 words into memcpy; a1 hits the underalign guard). Judge: a1, b1, b2 missed; a2 unclean (ov2 is an overlapping struct assignment, UB: ASan memcpy-param-overlap). c1.c missed; c2-c4.c rejected (host link fails: no main/driver), used only for the IR dumps.
- out/d1.c, e1.c, h1.c, i1.c: 3/4-word copies pointer<->pointer, pointer<->frame, negative and large offsets, stack-passed params, register pressure, calls in the live range. Judge (default pipeline, verifier re-run): e1.c same 54 of 75, i1.c same 53 of 75; d1.c and h1.c missed (0 lines): they reached the function only in Sonnet's runs with TCC_DISABLE_PASS=ra:load_sink (53-65 lines).
- out/f1.c: memcpy/memmove of 12/16 bytes from odd char pointers, packed-member struct copy: missed (guarded before reaching it).
- out/g1.c: hard-float float structs (VFP registers must not look like core ones): judge missed (0 lines, the function did not run), so the VFP-number check (4859) is untested by it.

**Open.**  In the default pipeline ra:load_sink moves the word-0 load behind the indexed loads (c3.c at -O1/-O2/-Os), so the batched scan fails on the first store's vreg; only copies with a frame-slot side (e1.c) still reach the function, so the pointer-to-pointer path is mostly dead code by default: weak, the code hardly ran there. 5..8-word copies were not reached at all (mem_inline emits memcpy); the register-free failure paths (4906, 4910) and negative dst_off never ran. Condition 1 for a symbol base was not retried (known report).

## `tcc_gen_machine_setjmp_mop`

- hash: a793ae41c4
- status: draft
- report: setjmp-store-through-pointer-dest-stale-base.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits a __builtin_setjmp: saves r4-r11 into a frame area, FP/resume address/SP/area address into buf[0..3], and leaves 0 (normal) or 1 (after longjmp, at the resume label) in dest.

**Needs.**
1. buf_reg is not IP (R12), since IP is overwritten by the area address before buf_reg is used.
2. buf_reg is valid until the last buf store (5380) and is not clobbered by the area address or dest allocation.
3. r4-r11 are stored before anything modifies them; the stores are not elided by the str cache.
4. SP stored in buf[2] equals SP at the resume label (no push or pop of scratch between the SP save and the label, for dest or buf).
5. Nothing is emitted between ADR and the label except the 5 instructions (pool flush, scratch save, elided MOV).
6. Everything the resume path reads (dest_reg, the writeback base) is valid after a longjmp: only r4-r11, SP, FP are restored.
7. The caches (mov_equiv, strldr, imm) are reset at the label (and no cached fact survives from before the setjmp).
8. Not inside an IT block (no flag/IT state is carried across the label).
9. Flags are not clobbered if live: `flags_safe` for MOV/ORR (no flag-setting) and flags live across the setjmp.
10. The ADR offset fits and `ind` before the ADR is stable.

**Checked by.**
1. 5333: excl 0x0FF0 excludes r4-r11 only. NOTHING for r12; whether tcc_ls_find_free_scratch_reg can return r12 was not checked.
2. 5333 / scratch_global_exclude (arm-thumb-scratch.c:47: regs other than 11/12 are excluded in later allocations). Partial.
3. 5342-5355 (stores in order, IP as base). `ot_check_str_imm` could elide a store through the cache: not checked.
4. NOTHING. 5370 allocates dest after the SP save at 5362. A scratch with save (push) there would move SP after buf[2] was stored, and the longjmp path would pop from a wrong SP. Not reproduced: no free-scratch pressure case found.
5. 5371 (reserve 24 bytes), 5388-5389 (ICE if ind differs). The check is by ICE.
6. NOTHING: dest writeback base (5393) is not reloaded after the resume label. NEW BUG: setjmp-store-through-pointer-dest-stale-base.md.
7. 5385 `codegen_internal_merge_point` (only at the label, after the B.W).
8. NOTHING (pool_flush_it_pending is not read; IT use around an op is not possible, as ADR is emitted via ot_check).
9. 5326, 5362, 5379, 5383, 5390 use flags_safe(); the flag state after longjmp is not meaningful, so a later reader of live flags would be wrong. Not tested.
10. 5388-5389.

**Tried.**
- out/a1,a2,a3,a4,b1,b2: setjmp result to a register/volatile/global, with 8-11 live values and 10 parameters, -O0..: same (36 of 40 lines ran).
- out/c1: setjmp in a loop with volatile state: same. out/c2: buf = &p->jb with a 40-int volatile array: same. out/c4: switch on the setjmp result with double/float live: same.
- out/c3, d1: store of the result through a pointer: o0, the new bug.
- out/d2, d3: result to a global or a volatile through a pointer after the call: same.
- b3, b4: unclean (hosts disagree, non-volatile locals modified after setjmp), no information.

**Open.**
- Lines 5325-5326 (buf NONE) and 5346 (area not a frame slot) never ran; 5389 is an ICE.
- No program found where dest allocation pushes a scratch (condition 4) or where the buf scratch is r12 (condition 1).
- The long long result (c3 f) was fine at all levels but the 64-bit dest kind was not tried further.
- The new bug is wrong at every level (verified: -O1/-O2/-Os print 696262678 / 0 for d1.c).

## `tcc_gen_machine_block_copy_mop`

- hash: 6569585f20
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md, cprop-load-redundant-over-block-copy.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits the copy of `size` bytes from a rodata symbol (+addend) into a frame slot: LDM/STM or LDR/STR in scratch registers below 64 bytes, above that r0/r1 plus the stub, unrolled LDM/STM or a loop, with a byte tail.

**Needs.**
1. `size > 0`, and the source is a valid symref.
2. The source address (symbol + addend) is a multiple of 4 when LDM/LDRD/word copy is used.
3. The destination frame offset is a multiple of 4 when LDM/STM is used.
4. Small path: the pointer and data scratch registers are distinct, and are saved and restored whatever PUSH does to SP.
5. Small path: after the LDM/STM chunks and the single-word loop, the byte tail starts at the right offset (pointers advanced by writeback or by the loop, which stops on its last word).
6. Large path: r0-r3, IP and LR hold nothing live (the allocator treats the op like a call); LR is saved in a leaf function.
7. Large path: the loop and stub forms copy exactly `size` bytes, tail by bytes, with the loop branch in range and the literal pool not flushed inside the loop.
8. No byte past `size` of the destination is written (strcpy fold).
9. The STR/LDR cache must not elide an LDR/STR of the single-word loop, and must be told that the copied slot changed.
10. Callers' IR facts: the op writes memory, so passes must treat it as a store into the slot.

**Checked by.**
1. 4558-4564.
2. Large path: 4582 (`frame_offset`, `addend` only, not the symbol address; falls back to memcpy, 4587-4596). Small path: NOTHING (strcpy-block-copy-unaligned-source-symbol.md covers the symbol address). str_strcpy.c: strcpy_prepare checks the addend; bci_image_sym aligns images to 4.
3. Small path: NOTHING in this function; str_strcpy.c: strcpy_prepare and block_copy_init.c check `offset & 3`.
4. 4608-4611, 4629-4634 (exclude masks), 4687-4690 (restore order).
5. 4678 (`tail_off`), traced for nwords 0-6 by hand.
6. ssa_opt_arm.c / ra_build_call_prefix (not read); 4579-4581 for LR. Ran in a leaf function at sizes 63-513 (e1.c): same.
7. 936-945 (range check 943), 937 (pool reserve), 963-967. Loop form (over 128 bytes with a stub, or above 16 words) ran in e1.c: same.
8. 4675-4683, 963-967: bytes; tail ran for strcpy sizes 1-513.
9. NOTHING: nothing here tells the cache about the slot written through r_dst; only the ones that ran were tried (h1.c t2 gives the right output; h1.c t1 is the cprop bug).
10. NOTHING in this function. It is false in ssa:cprop: new bug cprop-load-redundant-over-block-copy.md.

**Tried.**
- 2: d1.c (sizes 1-65, `aligned(4)` dest): same, 57 of 75 lines. Dest byte arrays at odd offsets cannot reach the op: strcpy_prepare declines them (the IR showed offset -22).
- 3, 5: d1.c, f1.c (bci struct inits with 2-64 words, pointers, leaf and non-leaf): same.
- 6, 7, 8: e1.c (strcpy of 63-513 byte literals in a leaf function with 6 live values): large path ran, same.
- 9: h1.c t2 (store, strcpy over it, reload through memcpy): right output. h1.c as a whole judges hit: its t1 (16-byte buffer, strcpy of 14 chars, p[0] reloaded) is cprop-load-redundant-over-block-copy.md (`TCC_DISABLE_PASS=ssa:cprop` repairs it), reduced in bc_cprop.c (hit).

**Open.**
- Lines 4587-4596 (memcpy fallback) and 4661-4664 never ran and no producer reaches them (both producers check `offset & 3`); not exercised.
- ra_build_call_prefix (condition 6) and the strldr cache invalidation (condition 9) not read.
- Hard-float, text_and_data_separation not tried.
- Weak: about 12 of 40 programs, almost all through strcpy and struct init; memcpy of a const array and the stack-const-string source (ir_opt_eval_stack_const_string) not tried.
