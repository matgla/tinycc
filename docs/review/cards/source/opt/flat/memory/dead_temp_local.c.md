# source/opt/flat/memory/dead_temp_local.c

## `tcc_ir_opt_dead_temp_local_elim`

- hash: 0e3bb6e554
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  It returns the number of instructions it turned into NOPs: walking the listing backwards, it deletes a non-call write into an anonymous temp-local slot (vreg -2...-9) when no later instruction reads a byte that write still owns, or when a later write that every path reaches overwrites all of those bytes.

**Needs.**

1. The instruction it deletes writes exactly `my_w` bytes at `my_off` of the slot its dest names.
2. No later instruction reads a byte that write still owns through an operand naming the same vreg in dest, src1 or src2.
3. No later instruction reads those bytes through a pointer made from the slot's address.
4. No later instruction reads those bytes through an operand whose vreg differs but which names the same frame bytes.
5. No later instruction reads those bytes through the fourth operand (pool[operand_base+3]).
6. An instruction whose dest names the slot overwrites those bytes; it does not merely read its dest.
7. A later write counts as overwriting only when every path from the deleted write reaches it.
8. The bytes a later write is credited with are no more than it really writes.
9. A call modelled as writing the slot (param 0) does not also read it (param 1).

**Checked by.**

1. 50-67: has_dest, STACKOFF + local, vreg -2...-9, struct dest skipped, width from btype (x complex, <= 64). The width is the operand's, not the instruction's: nothing checks an op whose real width is an immediate (BLOCK_COPY's size is its src2) or wider than its btype.
2. 96-137: k_order {1,2,0} sees a read in the same instruction before its write, 112-120 clamps to the byte, 108-111 makes a struct-typed read alive.
3. 139-205: one LEA/ASSIGN hop into a PARAM of memset/memcpy/memmove with an immediate size; every other use of the address is alive (202-205). NOTHING for an address taken before the deleted write: the scan starts at i+1 (77).
4. NOTHING here. The passes that rewrite an operand's vreg refuse a negative one (fusion/lea_fold.c:248, scalar/stack_addr_fold.c:176) or keep it (memory/param_copy_alias.c:499), and a complex conversion's result slot is a frame slot of its own that is never given a temp vreg (frontend/gen/type/cast.c: complex_cast_result_slot).
5. NOTHING: dtl_read_operand (27-34) reads k = 0,1,2 only. Only MLA/UMAAL/SMLA*/FMA* keep a value there, and ir/tccir.h:264-275 says they are written by ra passes, after every flat pass.
6. NOTHING for a dest that is read: 122-129 takes every has_dest dest as a clobber and never looks at is_lval. STORE_INDEXED's dest is its base pointer (ir/lifetime.c:714), but the only creator before this pass, fusion/disp.c:108, refuses a local base, and the frontend emits none.
7. 81-92: a back edge (target <= i) makes it alive, JUMP/JUMPIF and NO_FALLTHROUGH set past_branch, IR_HZ_BRANCH makes it alive. NOTHING for IROP_A_MAY_BRANCH, IR_HZ_NONLOCAL / IROP_A_RETURNS_TWICE and IR_HZ_ASM: none of them is a barrier.
8. 112-127 takes the cleared width from the later dest's btype. NOTHING for a dest whose real write is narrower: a struct dest is credited with 4 or 8 bytes, and BLOCK_COPY's real size is its src2.
9. NOTHING: 214-219 sets dead and the loop at 77 stops before the param-1 instruction is read.

**Tried.**

3. Union-cast temp slots whose address is taken before a later store (out/g1-g4, out/h1-h4, out/u1-u2): the member accesses become pointer or indexed stores, so no candidate exists; where the pass did delete the cast's store (h1-h3) every reader had already been forwarded by earlier passes.
4. A compound literal read through a pointer (out/v1-v4) becomes a real local, not a temp slot; complex and overflow shapes (out/z1-z6) never made the pass change the IR at -O1 or -O2.
5. No program: no op with a value in its fourth operand exists before this pass, so there was nothing to build.
6. Struct copies inside a union slot (out/q1-q4): scalarised, or lowered to __tcc_wcopy_N, so no indexed store through a slot appeared.
7. Reasoned, not built: a temp-local slot lives inside one expression and asm goto / setjmp are statements, so no write, barrier and read of one slot can straddle them.
8. Long double and complex slots (out/z1-z6, out/y1): every store into a slot is one btype-wide element, and in y1 the pass deleted only stores whose readers were already gone.
9. memcpy(&t, &t, n) is undefined behaviour and tcc rewrites memmove to __tcc_memmove, which the pass does not model (opt/include/opt_utils.h:166); explicit memcpy/memset on a slot (out/m1-m4, out/n1-n6, out/o1, o3, o5, o6, out/p1-p4) never made the pass change anything, because the address reaches the call through a real pointer and the one-hop test at 145-167 fails.

**Open.**

- Whole IR test suite (1311 files) at -O1, -O2 and -Os: the pass changes the IR in exactly five (out/scan_O1.txt, scan_O2.txt, scan_Os.txt). Four were judged "same": out/j_925_complex_mixed_widths.c (64 of 139 lines ran), out/j_bug_dead_temp_local_other_arm_write.c (83), out/j_bug_typed_overflow_operand_conversion.c (60), out/j_bug_union_cast_member_type.c (60). The fifth, tests/ir_tests/bug_yasc_defer_complex_return.c, needs yasc `defer`, which the judge's hosts do not compile, so it is unjudged.
- Eight of the forty judge calls are used: those four tests and out/o1.c, o3.c, o5.c, o6.c (all "same", 55-58 of 139 lines).
- LOG_IR_GEN is compiled out of armv8m-tcc and armv8m-tcc.debug, so the pass's own decision (vr, off, w, "overwritten" or "no-reader") was never observed; every statement above rests on the IR diff across the pass (chk.sh, ir.sh).
- The judge's "N of 139 lines" could not be mapped onto this file's line numbers (the function is 197 lines, 36-232), so the "not:" lists in the verdicts were not used.
- Not looked at: whether tcc_ir_frame_alloc can hand the same frame bytes to a vreg -1 operand and a temp vreg; the interaction with memory/ptr_local_fwd.c:862-867 and memory/param_copy_alias.c:495-499, which both name this pass, was not traced.

## `dtl_read_operand`

- hash: 2bf8bb3b44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Reads operand k (0 dest, 1 src1, 2 src2) of a compact IR quad into *out and returns 1, or returns 0 if the op has no such operand.

**Needs.**
1. k=0/1/2 selects dest/src1/src2 and nothing else (k is only 0..2 at both callers).
2. Returns 0 exactly when irop_config[op] lacks that slot, so callers never treat IROP_NONE of an absent slot as a read.
3. An operand index past the pool yields IROP_NONE whose vreg cannot equal a temp-local vreg [-9,-2].
4. Op is not NOP / has a valid irop_config entry (callers skip NOP).

**Checked by.**
1. dead_temp_local.c:97-98 and :153 (loops bound k to 0..2); lines 29-32 dispatch.
2. lines 29, 30, 31 (has_dest/has_src1/has_src2 tests); the tcc_ir_op_get_* helpers re-test the same flag.
3. NOTHING by a test here: tccir.h:1755/1765/1775 return IROP_NONE; I did not confirm irop_get_vreg(IROP_NONE) is outside [-9,-2].
4. dead_temp_local.c:79 and :152 skip NOP.

**Tried.**
3. a1.c: struct/long long/double conditionals with temp locals (4 of 6 lines ran, lines 32-33 never): same.
3. c1.c, b2.c: more conditional expressions: missed (function never reached).
Side result: b1.c and a2.c (t2) are `o0`: HardFault at -O0 and -O1 with BFAR=0x40400004 (the float 3.0f plus 4 used as an address). Verifier reduced it to `z + (c ? y : x)` on `float _Complex`: known bug complex-select-value-used-as-address.md (its condadd.c shape). Not related to this function.

**Open.**  Weak: the code hardly ran. The src2 path (lines 32-33) was never executed, only 4 of 6 lines ran in one program. The real risk is in the callers' use (reads via dest, k==0 treated as pure write), not in this function. Caller body past line 185 not reviewed.
