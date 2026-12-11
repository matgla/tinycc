# source/opt/flat/fusion/gens_fusion.c

## `ir_gen_deref_indexed_fusion`

- hash: 3b544b5e5e
- status: draft
- report: flat-deref-indexed-load-before-store.md, flat-deref-indexed-scaled-load-drops-unsigned.md
- by: GLM-5.4 (low), 2026-12-03
- kind: rewrites

**Says.**  For an instruction (not LOAD/STORE/jump/call/return) with an operand that is a dereference of an address held in a temp whose only definition is an ADD, turns that ADD into a LOAD_INDEXED (base + index << scale when one ADD input is a SHL #1..3, or base + #imm in -255..4095) and replaces the operand by the loaded value; the SHL becomes a NOP. Returns the number of rewrites.

**Needs.**
1. The option `opt_indexed_memory` is on.
2. The consumer's src1/src2 are value operands, i.e. the rewrite of a lval operand means "load here" (not LOAD, STORE, jump, call, return, ASSIGN, POSTINC forms).
3. The lval operand is a real dereference: an address in a vreg, not a stack variable's value.
4. The access has one register: not a struct, not _Complex.
5. The address temp has exactly one use, this one, so the address is never needed elsewhere.
6. The address's reaching definition is an ADD that dominates the consumer in the same block, with nothing in between that makes the index range not one block.
7. SHL form: the shifted temp has exactly one use; the shift amount is a constant value 1..3; index and base are plain registers (no stack slot, no second dereference); the SHL is in the same block as the consumer.
8. SHL form: base and index are not redefined between the SHL and the consumer (the load reads them at its place).
9. Displacement form: `opt_disp_fusion` on; one ADD input is a constant value (not a dereferenced constant) and the other a vreg; the displacement is encodable; base is a plain register; not a 64-bit access; base not redefined between ADD and consumer (register or through a pointer).
10. No store, call or volatile access between the ADD and the consumer writes or reads the loaded location (the read moves from the consumer up to the ADD).
11. The new operand carries the access type: btype and signedness of the dereference; the access marks (alignment, volatility) are kept on the base.
12. The displacement is encodable by the backend for every access size that reaches the form (float 4092, byte, half, negative).
13. With two dereferences in one instruction the second rewrite still sees consistent DU data and the refreshed instruction.

**Checked by.**
1. 585.
2. 599-604 (a list of excluded opcodes; FUNCPARAM, TEST_ZERO, CMP, CVT, SELECT, ASM_INPUT, IJUMP, BLOCK_COPY and the rest are admitted, BLOCK_COPY/SETJMP-like only fall at 4). Completeness of the list: NOTHING.
3. 614, 619 (`is_lval && !is_local && !is_llocal && has_vreg`). A dereferenced constant passes it: known bug `deref-indexed-takes-dereferenced-constant-for-offset.md` for the displacement branch (705-712); the SHL amount (683) is named there too.
4. 634.
5. 640 (`ir_opt_du_uses == 1`; the counter saturates at 2 and counts src1, src2, a STORE's address and the MAC accumulator only). Uses in other operand slots: NOTHING.
6. 643 (the last definition by index, `ir_opt_du_def`; no single-definition or dominance test), 695 and 729 (`ir_xform_same_block`). NOT for VAR-typed addresses whose definition is not the last one: NOTHING.
7. 679, 683-686, 690 (tests `is_llocal` only, which nothing builds; a stack-slot index is admitted here and refused by `ir_gen_indexed_memory_fusion`), 692, 695. Stack-slot index: NOTHING.
8. NOTHING in this function (`ir_gen_indexed_memory_fusion` has the loop).
9. 701; 705-715 (`is_lval` not tested: the known bug of 3); 718; 720; 725; 735-745 (register definitions only). Base or index written through a pointer: NOTHING (only reachable with a VAR base, see 6).
10. NOTHING. `ir_xform_same_block` (695, 729) excludes CALL, MEM_WRITE, MEM_READ, VOLATILE from its hazards by design.
11. 765 (btype), 766-767 (`is_unsigned` copied in the displacement form only), 771 (marks). Narrow dereferences get an explicit LOAD from the front end, so the SHL form with INT8/INT16 was not reached.
12. 718 (range only; -255 is unreachable from the front end, it emits SUB). Backend encodability: NOTHING.
13. 627, 785; the DU is not rebuilt after the first rewrite (the new temp is outside it, harmless).

**Tried.**  (all in `out/`, judged with `out/myjudge`: the same pipeline with `TCC_REVIEW_DIR=$DIR/review`, because `DIR/judge` could not link its coverage compiler: the shared `glm5b/oc/work/cov` has held gcov-instrumented objects since 21:25 that the rsync keeps)
- 10, hit: `c2_store_between_scaled.c`, `c1_store_between_disp.c`, `c7_call_between.c`, `c12_call_between_scaled_arg.c` (store through a pointer, or a call, sequenced between the address and the dereference). Right at every level with `-fno-indexed-memory`. Report written.
- 8, only with programs that are undefined (the write to the index or base is unsequenced with its read): `c4_base_local_written_opaque.c`, `c5_index_local_written.c`, `c8_index_local_written_call.c`: the dump shows `LOAD_INDEXED V0` placed after the write to V0, the hosts disagree (gcc reads the new value), the judge says unclean. `c3_index_param_rewritten.c` is rejected by clang (-Wunsequenced). `c6_index_param_written_ptr.c` (the parameter written through a pointer between): same, 88 lines ran.
- 2: CMP, TEST_ZERO, FUNCPARAM (call argument), FADD, SAR, SHR, AND consumers: `s1.c`, `s7.c` in the dump, `p4_uint_deref_shr.c`, `p5_float_scaled.c`, `g1_two_derefs.c`: same (88-105 lines ran). Not tried: SELECT arms, ASM_INPUT, IJUMP, BLOCK_COPY with a non-struct btype.
- 5: `s8.c` `*(a = p + 4)` with a later read of `a` and with `&a`: not rewritten (two uses). No program with an uncounted use was found.
- 6: a pointer variable as the address (`a1`-`a3`, `b1`, `b2`): the front end always copies it (`ASSIGN T <- V0`), so the definition is not the ADD and the function declines; not attacked beyond that.
- 7: stack-slot index: not reached (`e1_local_index.c` not judged; the front end loads locals into temps). Short index: `p2_short_index.c` same. Scale 3 on an int access, SYMREF base: `s7.c` t5, `p1_symref_base.c` same.
- 9: float at 4092 `f2_float_disp_4092.c` same; `long long` displacement `s7.c` t10 declined (725); `f3_ll_shift_scaled.c` and `p3_unsigned_minus4.c`, `p6_double_scaled.c` are invalid programs (misaligned / out of object on the host), not evidence.
- 11: not reached with a narrow dereference (`s3.c` a1-a3: LOAD, the sibling's work).
- 13: `g1_two_derefs.c` (both operands deref, plus a third): same.

**Open.**
- 10 is a real miscompile; the same shape is also taken later by `ssa:deref_indexed` (with `TCC_DISABLE_PASS=gen:deref_indexed_fusion` set, which does not reach this generator, the programs stay wrong), so fixing this function alone does not fix the four programs.
- 6 for VAR-typed addresses: `ir_opt_du_def` returns the last definition by index without a dominance or count test; `s8.c` `a` shows a VAR address defined directly by the ADD reaching line 643. Not attacked with several definitions.
- 3 for the SHL index: `i << *(int *)8`-like (a dereferenced constant as the shifted value) is the known bug's second half; the README names the shift amount only. Not judged (the host cannot read address 8).
- 8 and the pointer-written base of 9 have no line; every program that reaches them needs an unsequenced read and write, so no `hit` is possible from valid C unless a VAR address with several definitions (see above) opens a way.
- `TCC_DISABLE_PASS=gen:deref_indexed_fusion` has no effect on this generator (`tcc_ir_opt_run_gens` does not consult it): bisecting with it misleads.
- Not reviewed in the tree: the backend's lowering of LOAD_INDEXED (condition 12) and `ir_range_safe_except`'s hazard set.
- 2026-12-04 (Claude Opus 5.5): Sonnet 5.5 (review of try_demote_scratch_conflict) found the scaled-index form drops is_unsigned (line 766-767): flat-deref-indexed-scaled-load-drops-unsigned.md; judged hit.

## `ir_gen_indexed_memory_fusion`

- hash: c92fa682d8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: rewrites

**Says.** Returns 0, or rewrites a `LOAD`/`STORE` whose address is `base + (index << s)` (SHL, ADD; s in 1..3) or `base + index`
(register register, or global address + register) into `LOAD_INDEXED`/`STORE_INDEXED` with the SHL and the ADD turned into NOPs,
when the address has that one use and nothing between the SHL and the memory op jumps or redefines base or index.

**Needs.**

1. The option is on (otherwise the backend forms are not expected).
2. The instruction really is a LOAD or STORE, and the address is taken from src1 (LOAD) or dest (STORE).
3. The address is a vreg and not one half of a `_Complex` access.
4. The address vreg's value at the memory op is exactly what that one ADD computed: the ADD is its reaching definition,
   and nothing else uses it.
5. The memory op does not use a stack variable (`VAR` vreg) directly as address without a def to look at.
6. Scaled path: the SHL result feeds only the ADD; the shift is a constant 1, 2 or 3 and is the same number the backend applies.
7. Scaled path: the index operand and the base operand have at the memory op the value they had at the SHL / ADD
   (nothing between redefines them, no control flow joins in between, nothing writes them through a pointer).
8. Scaled path: index and base are things the index slot / base slot of the backend can express (no stack-local index,
   no lvalue base, a base the backend can materialize).
9. Unscaled path: the ADD comes before the memory op; not two addresses; index is a register value and base a register value
   or a global address; no double indirection for index; base is a plain register.
10. Unscaled path: same stability of index and base between ADD and memory op (item 7).
11. The width and signedness of the access survive: the load reads at the deref's width and sign, the store writes at the
    deref's width and sign.
12. Volatile, underalign and alias marks of the deref are not lost.
13. The rewrite is complete and reversible on failure: four new pool slots, op restored when the pool is full, the SHL and the
    ADD are NOP'd only on success.
14. Def-use counts used are not stale in a way that hides a use (the counts come from before the pass started).

**Checked by.**

1. 370.
2. `gens_fusion.c: fusion_gens[]` (dispatch on op), 375-376.
3. 378, 382.
4. 389-398: `ir_opt_du_def` gives the last def before `i` (du_chains.c:187), 397 needs exactly one use. `def_cnt` is NOT
   looked at: a PARAM with several definitions is caught only because the single use must be the memory op. A label reached
   from elsewhere between the ADD and the memory op: NOTHING (456/512 reject jumps, not labels). It is unreachable as the IR is
   built: the deref'd operand of a multi-def PARAM or VAR is always a fresh TEMP copied from it (ASSIGN), so the def is not an ADD.
5. 386, loads only. For stores: NOTHING (a STORE through a VAR vreg whose last def is an ADD would be rewritten into a store to
   `base+index`). Not reachable with the IR forms I could produce (see Tried).
6. 432 (uses of the SHL result), 436 (const), 440 (1..3), 551 (scale imm taken from the same `imm32`).
7. 454-464 (scaled) and 510-519 (unscaled): reject a JUMP/JUMPIF in the window and a dest vreg equal to base or index. A write
   through a pointer to an address-taken index or base (call, asm) in the window: NOTHING here. The ARM twin has it
   (`ssa_opt_arm.c: arm_indexed_operands_hold`, `ir_xform_range_preserves_memory`).
8. 444, 446. A constant (IMM) base in the scaled path is accepted: NOTHING, not tried.
9. 474, 478, 480-492, 499, 501.
10. 510-519.
11. 525 with `irop_indexed_load_dest` (tccir_operand.h:299: dest gets the deref's btype and is_unsigned). Store: 553-556 keeps
    the deref operand in slot 0, so the width is the backend's to read; nothing to test here.
12. 550 `irop_carry_access_marks`.
13. 530-535, 565-567.
14. `run_gens.c: tcc_ir_opt_run_gens` builds the DU once; the pass only NOPs instructions, so counts can only be too high.

**Tried.** All programs in `out/`, all "same" (hosts and tcc -O0 agree) unless said. No program hit a known bug.

- 4 (label between def and use), 5 (store through VAR): t3.c, t7.c (`if (c) goto L; p = a + (idx<<2); L: *p = 1;`), t5.c (char/short/long long
  locals assigned from an ADD): the IR always copies through a TEMP, the function declines (dump).
- 7/10 (address-taken index or base written in the window): b1_1, b1_2 (`asm "+m"(idx)`), b1_3, b2_1 (`(set(&idx,5), base[idx])`), b2_2:
  fused, still same. The dump shows the fused load placed after the call; the copy `param_copy_alias` made before keeps the old value.
  Not guarded here; attacked, not broken.
- 6: b3_6 (`idx << 0`, `idx << 5 >> 3`, struct of 16 bytes = SHL #4, not fused), b4_2 (`base[idx++ << 2]`, `(idx += 2) << 2`).
- 8/9/10: t6.c, b3_2 (char array through a global address, global store and call in the window), b3_5 (`(base+idx)[idx]`, two loads
  of one element), b4_5, b2_5 (global pointer, conditional pointer).
- 11: b3_1 (signed/unsigned char and short arrays, unsigned int array, load), b4_1 (short / char index parameters, narrow loads and
  stores), b5_4 (narrow stores of wide values), b2_4 (long long, double, float, struct), b3_3 (packed struct arrays).
- 12: b3_4 (volatile array, load and store).
- Loops and realistic code: b4_3, b4_4, b5_1 (stores with a call in the value), b5_2 (pointer walk, struct array), b5_3 (negative index, recursion).
- b1_7 gave "o0": my program read before an array (undefined), withdrawn.

**Open.**

- Lines that never ran: 371, 379, 383, 398, 433, 437, 441, 445-447, 462, 479, 484, 500-502, 517, 526, 533-534. Most are guards
  against IR shapes the front end did not produce in my programs (stack-local index, lvalue base, constant index beside a
  global address, offset used twice, a jump or a redefinition in the window). They are untested, not proven.
- An IMM base in the scaled path (446 does not reject it, 452 treats it as "no vreg") was not tried: no portable program.
- A write through a pointer to an address-taken index or base inside the window is not checked by this function (item 7);
  it worked in five programs for a reason outside the function.
- Coverage was 56 to 106 of 137 lines per program; b5_2 (pointer walk over struct arrays) ran 56 lines only, the loads went
  through VAR copies.

## `ir_gen_mla_fusion`

- hash: ba5c88f7b5
- status: draft
- report: mla-fusion-accum-written-between.md, mla-fusion-dest-read-between.md, mla-fusion-loop-join-between.md, mla-fusion-mul-result-two-defs.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  At an ADD whose one operand is the single-use result of a MUL/SMULL/UMULL in the same straight line (-O2, -Os), it rewrites the MUL into an MLA (or SMLAL/UMLAL when the sum is stored straight back to the 64-bit accumulator) that writes the ADD's destination at the MUL's position, takes the other ADD operand as accumulator, and turns the ADD (and the store) into NOPs.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The MUL's result vreg has exactly one use, the ADD (every operand slot counted).
2. The MUL's result vreg has exactly one definition, the MUL, so that no path reaches the ADD with another value of it.
3. The ADD runs exactly once after each run of the MUL: no jump target (loop head, join) between them, the ADD is not a jump target, no branch between.
4. The accumulator has the same value at the MUL (where the MLA reads it) as at the ADD: nothing between writes its vreg, its home slot (`P <-- T [STORE]`), or its address (store through `&p`, call).
5. The ADD's destination (for the long form also the accumulator pair stored back) is neither read nor written by any instruction between the MUL and the ADD, because the MLA defines it at the MUL.
6. The operands can be encoded in an MLA: no symbol references, no non-lvalue STACKOFF accumulator, no immediate multiplicand (32-bit form); multiplicands and accumulator are not memory reads whose value could differ at the new place.
7. 32-bit form: MUL and ADD are plain 32-bit ops (no 64-bit or narrow operand folded in without its extension).
8. Long form: the sum is stored back into the accumulator pair (SMLAL/UMLAL accumulate in place); the store is the next instruction, not a jump target, takes the ADD's only result; signedness of the MLAL comes from the MUL.
9. Long form: a multiplicand that is (a copy of) the accumulator's low half is replaced by the accumulator operand only while the copy still equals the accumulator's current low half.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or
NOTHING.

1. 283 (`ir_opt_du_uses != 1`; du counts src1, src2, dest-as-address and the MLA accumulator; a slot-3 operand of SELECT/LOAD_INDEXED/STORE_INDEXED is not counted, see Open).
2. NOTHING. 227 and 237 use `ir_opt_du_def`, which gives only the last def; `ir_opt_du_is_single_def` is never asked. Report mla-fusion-mul-result-two-defs.md (b4_two_def_mul_result.c, hit).
3. NOTHING. 286 `ir_xform_same_block` tests branches only; `xform.c` leaves IR_HZ_JOIN/JOIN_END out as a legacy gap; 308 tests `q->is_jump_target` only for an lvalue accumulator that 292-294 already refused. Report mla-fusion-loop-join-between.md (b3_loop_join.c, hit).
4. NOTHING. 297-302 sees only the last def before the ADD; a STORE into a PARAM is no def in `du_chains.c`, a store through `&p` or a call is none either. Report mla-fusion-accum-written-between.md (b1_accum_param_written.c, b1b_long_accum_written.c, b1c_accum_param_address_taken.c, all hit).
5. NOTHING. Nothing looks at `add_dest` between 286 and 345. Report mla-fusion-dest-read-between.md (b2_dest_read_between.c, b2b_long_dest_read_between.c, hit).
6. 249-253 (SYMREF, non-lval STACKOFF accumulator), 281-282 (lvalue non-local multiplicand, immediate multiplicand), 292-295 (`ir_gen_operand_derived_from_memory`: any LOAD or lvalue in the operand's def chain refuses; a stack-passed parameter or a VAR operand refused too).
7. NOTHING. The code never looks at operand widths. See Tried.
8. 313-333: the store must be the next non-NOP (315-318), `src1` of the store is the ADD's dest (321), the store's dest vreg equals the accumulator's (321), the ADD dest has one use (313), `long_mla && store_idx < 0` returns 0 (332); 336 sets `is_unsigned` from the MUL op.
9. NOTHING. 339-342 follows ASSIGN/LOAD copies to the accumulator vreg (149-170) without checking that the accumulator was not rewritten after the copy.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 7: `v8.c` (IR only): `(unsigned long long)(a*b)+c`, `(long long)(a*b)+c`, `unsigned char r = a*b+c`, `(signed char)(a*b+c)`, `unsigned short` and `unsigned char` operands, `c + t` with `t = a*b`: a copy, SHL/SAR pack or narrowing op always stands between the MUL and the ADD, or the operands come through `[LOAD]` (refused); only the 32-bit forms fused. c1.c (judge, "same"): immediate accumulators 0x12345678 and -1, `a*b + c*d`, `a*b + a`, `a = a*b + c`, `c + a*a + b*b`, `a*b + a*b` (dup_mul refuses), `a*b + (a*b ^ c)`.
- 9: `c4.c` (judge, "same"): `acc += (ull)(unsigned)acc * u2(b)`, a copy of the low half taken before `acc ^= k`, signed variant: the low half comes through `T <-- P0 [LOAD]`, which 292-293 refuse, so 339-342 never ran; no program found that reaches it.
- 8: `c3.c` (judge, "same", store path 316-323 ran): `acc += (ll)e1(a)*e2(b)`, unsigned, three SMLAL in a row with `-=`, `(ull)(ll)e1(a) * e2(b)`, negative and large values.

**Open.**  Whole function read (lines 206-363, helpers 149-204); no part skipped.
- A VAR accumulator is always refused in my runs (gdb: `ir_gen_operand_derived_from_memory` returned 1 at once for it; I did not find which test) and so is a stack-passed parameter (5th and later); so the "VAR whose last def is after the ADD" hole of 297-302 was not exercised. A PARAM or TEMP accumulator is the case that fuses.
- du counts only src1, src2, a store/lvalue dest and the MLA accumulator as uses. SELECT, LOAD_INDEXED and STORE_INDEXED have a slot-3 operand that is not counted; at this stage (before select and indexed fusion) none of them exists, but `indexed_load_fusion`/`indexed_store_fusion` run in the same `run_gens` loop with a stale du; I did not build a program for it.
- Lines never run in my judged programs: 251-253 (SYMREF and STACKOFF refusals), 287 (a branch between MUL and ADD), 301 (the `adef >= mul_idx` refusal: a VAR accumulator never got that far), 308-309, 333, 340-342.
- Mixed-signedness long forms (`(ll)(unsigned)x * (int)y`) and `mla_fusion` after `ir_gen_rotate_fusion` changes in the same loop (stale du) not tried.
- `TCC_DISABLE_PASS=gen:mla_fusion` has no effect (the entry is a plain table row, not an OPT_GEN macro); `-fno-mla-fusion` switches the generator off.
- About 35 programs judged; 7 hits (4 distinct causes), the rest "same", "missed", "unclean" or "rejected" (t8.c, t13.c: my own invalid programs).

## `ir_gen_rotate_fusion`

- hash: 72ee1ff104
- status: draft
- report: rotate-fusion-crosses-jump-target.md, rotate-fusion-drops-deref-of-shift-result.md, rotate-fusion-source-written-through-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `OR(SHL(x,a), SHR(x,b))` with a+b=32 into `ROR(x,b)` at the OR and NOPs both shifts.

**Needs.**
1. Each OR operand is the shift's result itself, not a dereference of it.
2. The definition found for each operand is the one that reaches the OR on every path.
3. No jump enters between the first shift and the OR.
4. The shift results have no other reader.
5. One shift is SHL, the other logical SHR, with constant amounts in 1..31 summing to 32.
6. The amount operands are constants, not reads through a constant address.
7. Both shifts read the same bytes: same vreg, lvalue-ness, offset, width and signedness.
8. The source has the same value at the OR as at both shifts, including writes through its address.
9. A volatile source is read as often as the program says.
10. OR, shift results and source are not 64-bit.
11. A narrow shift destination does not truncate what the OR reads.
12. Neither the OR nor a shift carries a barrel-shift annotation.

**Checked by.**
1. NOTHING (report)
2. NOTHING: lines 57-58 take the last positional definition (report, with 3)
3. NOTHING: line 120 omits joins (report)
4. line 81
5. lines 69-96
6. NOTHING: line 87 tests the operand kind only
7. lines 100, 105-106 for vreg and lvalue kind; offset, width, signedness: NOTHING
8. line 109 for direct writes; address-taken value read: NOTHING (report)
9. line 33 for lvalue reads only; otherwise NOTHING
10. lines 115-116
11. NOTHING: only 64-bit is refused
12. NOTHING in this function

**Tried.**
- 6: not run (needs a fixed address, no valid host program).
- 7: cplx.c (struct fields, u64 halves, _Complex parts), width.c (u16/s8 casts): same, but lines 104+ never ran, so not attacked.
- 9: not run.
- 11: narrow.c (u16 local and cast of `x << 8`): missed, the cast is lowered as two more shifts.
- 12: not run.

**Open.**  Conditions 6, 7, 9, 11, 12 are hardly exercised. `TCC_DISABLE_PASS=gen:rotate_fusion` and `=fusion` did not change the judge's verdict on join.c: the fusion generator table has no TCC_DISABLE_PASS switch (`tcc_ir_opt_run_gens` asks none), so attribution rests on the IR dump (gens_fusion.c:126 is the only producer of ROR). Hits: join.c, ifvar.c (jump target), srcw.c (address-taken source), deref2.c (deref).

## `rot_source_stable`

- hash: f5a3c1de91
- status: draft
- report: rotate-fusion-source-written-through-address.md, rotate-fusion-crosses-jump-target.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the rotate source has the same value at the OR as at the first shift, so the ROR may read it at the OR.

**Needs.**  1. A TEMP (non-lval) is a single-def value: fine anywhere.
2. An lval VAR/PARAM read is its own local slot, not a deref (irop_is_local, not llocal).
3. The slot's address has not escaped, and it is not volatile.
4. No instruction in [from,to) writes the vreg (direct dest, incl. STORE whose dest is the vreg).
5. A non-lval VAR/PARAM is not modified through its address (call, pointer store) between the shifts and the OR.
6. No jump target in the range (caller's job).

**Checked by.**  1. line 27-28.
2. lines 30-31.
3. line 33 (addrtaken/is_volatile).
4. lines 36-40 (irop_config[STORE] has_dest=1, so a STORE to the slot is seen).
5. NOTHING for the non-lval path (no addrtaken test at line 27-28) - open report rotate-fusion-source-written-through-address.md.
6. gens_fusion.c: caller uses ir_xform_same_block (line ~121); report rotate-fusion-crosses-jump-target.md says it is insufficient.

**Tried.**  Sonnet: only read. g1.c (verifier: rotates of a PARAM, of a VAR, and of a loop-carried VAR): same at every level, 12 of 16 lines (not 28, 31, 34, 39).

**Open.**  The scan stops at `to`, the OR itself, which is fine since the OR reads the source after the scan. Not tried: llocal vs. non-local lval with differing flags (caller rejects mismatch).

## `ir_gen_is_mla_mul_op`

- hash: d59402d512
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is MUL, UMULL or SMULL.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  g1.c, g2.c, g3.c (verifier): same, 2 of 2 lines.

**Open.**  nothing

## `ir_gen_is_long_mla_mul_op`

- hash: 851d9175de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is UMULL or SMULL.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  g2.c, g3.c (verifier: `acc += (long long)a * b` loops, unsigned 64-bit accumulate): same, 2 of 2 lines.

**Open.**  nothing

## `ir_gen_operand_aliases_accum_low`

- hash: 55822e7143
- status: draft
- report: mla-fusion-long-store-back-matches-vregless-accum-and-dest.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 if op is, directly or through up to 6 ASSIGN/LOAD copies, the same vreg as the long-MLA accumulator low part.

**Needs.**  1. A 1 answer is true: the value really equals the accumulator.
2. A 0 answer may be wrong only in the safe direction (caller refuses/handles aliasing); a missed alias is the unsafe direction.
3. Chain through LOAD only valid if the loaded memory is the accumulator's home (a LOAD src1 vreg compared by vreg, not memory contents).

**Checked by.**  1. line 156 compares vregs; line 166-169 follow only ASSIGN/LOAD def (du def before use_idx).
2. NOTHING beyond the depth cap (depth>6 returns 0, the unsafe direction); a copy chain longer than 6 or through other ops (e.g. ADD x,0, casts) is missed.
3. line 169 follows a LOAD's src1 which for lval operands is the address/slot, so LOAD of an lval copy compares vregs of the slot.

**Tried.**  Sonnet: not run. Verifier: g2.c and g3.c (64-bit multiply-accumulate of parameters, of a loop accumulator, of the accumulator's own low word) did not reach it ("did not run"): the call at gens_fusion.c:342 needs a long MLA whose result is stored straight back to the accumulator's slot (store_idx >= 0) after the memory-derived gate (295-297) let it pass. Rework 2026-12-10 (judged with --func ir_gen_mla_fusion added, to see where the caller stops): out/g4.c (a[1] = -5 + x*y into an escaped stack array; *p += x*y; *p = t + (int)t*y) and out/g7.c (g = 100 + x*y and g = c + x*y into a global, s[1] = 5 + x*y, *p = c + x*y; all parameter inputs) stop at gens_fusion.c:298 (the memory-derived gate; 300-304 never ran); out/g5.c (call-result inputs) the same; out/g6.c (register-only 32- and 64-bit multiply-adds, returned) passes the gate but has no store, so 317-326 never ran. IR dumps (-O1/-O2/-Os) of *(T*)(intptr_t)acc = acc + x*y keep the truncation ASSIGN (T1 <-- P0), so the store address is never the accumulator vreg. All same, no MLA produced. Rework 3 (2026-12-10, from the caller chain): mla_fusion runs only at -O2/-Os (opt_mla_fusion, libtcc.c:5340) in run_opt_pipeline (function_pipeline.c:82), between compact_nops_pre_jthread and compact_nops_pre_slfwd; a widened variable operand is `T <-- V [LOAD]` there, which the memory-derived gate refuses, so the inputs must be computed ((a + 1), (b ^ 3), call results). out/g8.c (g = 100 + (ull)(a+1)*(b^3) and three more stores to globals) reaches line 342: accumulator #100 and store dest GlobalSym both have vreg -1, so line 324 matches (IR: `GlobalSym***DEREF*** <-- T0 MLA T2 + #100`); the function then returns 0 at line 166-167 (T0's def is an ADD, in h2 a CALL). Verdict hit at -O2/-Os (the stores are lost: useless_function_body deletes the body); out/g9.c (same store, function also returns a value) hit: -O2/-Os compile error `unable to lower 64-bit MLA` (codegen.c:5380). Both: mla-fusion-long-store-back-matches-vregless-accum-and-dest.md. The 1 answer (op's vreg == accumulator vreg) still needs a vreg accumulator that is also the store's address, which no program produces.

**Open.**  The 1 answer (lines 156-157, and through ASSIGN/LOAD at 166-169) was not run: it needs accum_vr >= 0 equal to the store's address vreg, a 64-bit value used as a 32-bit address with no truncation copy between (IR dumps keep the truncation ASSIGN). Whether the caller treats 0 as safe was not checked.

## `ir_gen_operand_derived_from_memory`

- hash: d19c5f5dc0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if op, or anything it was computed from (to depth 8), is a memory read; depth overflow answers 1.

**Needs.**  1. A 0 answer means no memory read feeds the value (else a rewrite moving it across a store would be wrong).
2. Every def kind that reads memory is recognised.
3. Operands of the defining op are all followed (src1, src2, MLA accum).

**Checked by.**  1. line 177-178 depth overflow answers 1 (safe); lines 179-182 operand lval/llocal.
2. lines 189-191: LOAD, LOAD_INDEXED, LOAD_POSTINC; other readers (FUNCCALLVAL result, SWITCH_LOAD, BLOCK_COPY, ASSIGN from lval) - ASSIGN with lval src is caught by recursion on src1 at 179. A call result is a value, not a memory read, but depends on memory: NOTHING.
3. lines 193-200; irop_config has_src1/has_src2 used; MLA accum at 199 (tcc_ir_op_get_accum, no has-check beyond op).

**Tried.**  g2.c, g3.c (verifier: MLA of loaded array elements, of parameters): same, 17 of 26 lines (not 178, 182, 196-203). Sonnet: not run; a FUNCCALLVAL-derived value moved across a store is not a memory read, and the call itself is not reorderable by the callers anyway.

**Open.**  A def of a multi-def VAR vreg: ir_opt_du_def gives the last def before use_idx only if du->def is single-def; for multi-def vregs the result may be a stale def. Not examined.
