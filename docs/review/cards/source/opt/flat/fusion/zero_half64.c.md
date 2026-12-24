# source/opt/flat/fusion/zero_half64.c

## `tcc_ir_opt_zero_half64`

- hash: 604fbfd1ef
- status: draft
- report: insert-orig-index-zero-alias.md, zero-half64-drops-live-half-in-64bit-merge.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Fills `ir->zero_half64[orig_index]` with which 64-bit source halves are known zero and which result halves the emitter need not write, and returns the number of marks made.

**Needs.**
1. A TEMP/VAR with a recorded mask or a dead half has exactly one definition, counting every writer.
2. A coalesced class member is neither known nor dead.
3. A VAR changed or read through memory (address taken, volatile, asm, captured) is excluded.
4. An lvalue operand or destination says nothing about the vreg's halves.
5. A use read before its definition in program order gets no false mask.
6. Each mask over-approximates the bits the emitter really produces, for every op in zh_result.
7. A non-pair operand widened to 64 bits has a zero high word in the emitter, on every op.
8. An immediate's imm64 equals the 64-bit pattern the emitter materializes.
9. Pass 3 sees every instruction that reads either half of the vreg.
10. "Use ignores half" holds only where the emitter lowering of that use does not read the register, and that lowering receives the bits.
11. A dead-half mark takes effect only where an unwritten half is harmless (a memory destination owes 8 bytes).
12. Each instruction's `orig_index` names it alone, and no operand is rewritten after the pass.
13. Stale bits from an earlier run are cleared, and indexes stay in bounds.

**Checked by.**
1. 451-471, 596/598 (`def == i`); see report zero-half64-drops-live-half-in-64bit-merge.md. ASM_OUTPUT has a dest (`ir/gen/config.c`), so it is counted.
2. 479-490.
3. 493-494 (101-114, 122-131).
4. 165, 248, 326, 441 (comment only), 528, 600.
5. 429, 434 (entries start as ZH_ALL), 468-471.
6. 184-229 for immediate counts and pair sources. For SAR of a non-pair source into a pair: NOTHING (mask says high zero at 161-162, while `arm-thumb-alu.c: thumb_emit_shift64_mop` sign-extends with `asr #31`).
7. 161-162 relies on `arm-thumb-alu.c: thumb_emit_data_processing_mop64` and `tcc_gen_machine_assign_mop_ex`, which zero-extend. The SAR exception is in 6. For a STRUCT-typed (non-pair) operand of 8 bytes: NOTHING.
8. NOTHING for an F32-tagged immediate in a FLOAT64 slot (imm64 returns the 32 float bits).
9. 367-368, 619-626 (src1, src2, MAC accumulator). Reads through the dest slot: NOTHING (assumed to be 32-bit addresses).
10. 240-314, 322-333, matched against `thumb_emit_data_processing_mop64` and `thumb_emit_shift64_mop`; `ir/codegen.c` passes the bits at the 64-bit ALU and assign sites (the one site passing 0 requires a 32-bit AND).
11. 600.
12. `regalloc.c` call order for the rewrites; unique `orig_index`: NOTHING, see report insert-orig-index-zero-alias.md.
13. 533-539, 548, 584, 336-346.

**Tried.**
- 6, 7 (SAR): `(long long)signed_char >> n`, random `(u64)((s64)x >> k)` and `(s64)(int)x`: same. No IR with a pair SAR of a non-pair source was confirmed to exist.
- 7 (STRUCT): 8-byte struct and union built from a shifted u64 and passed by value (cplx.c): same.
- 8: u64/double punning through union and memcpy: same. No F32-tagged FLOAT64 operand was confirmed to exist.
- 9: MAC with 64-bit and 32-bit accumulators, loop accumulation (mac.c, r100-r107): same.
- Others attacked: 24 random straight-line, branchy and loop programs (r0-r15, r100-r107); setjmp, computed goto, address-taken, asm `+r`, volatile (var.c); swap loops and loop-carried values (swap.c); value carried across iterations and compares with zero (nest.c): all same.

**Open.**
- The code hardly ran for VARs: no program reached 522-523 or 599, so no single-def VAR was ever given a mask or a dead half. Condition 3 is read, not tested.
- Lines 395, 539 and 592 never ran.
- `_Complex` pairs (`irop_needs_pair` is true for them) got only one trivial copy.
- Nested-function capture was not run (the judge's clang rejects it).
- How the merge report gets past the census was not investigated.

## `zh_mask_bits`

- hash: cdafd54c68
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns ZK_LO/ZK_HI bits for each half of a mask that is exactly 0.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  none

**Open.**  nothing

## `zh_drop_addr_taken_vars`

- hash: e48b6e0a3a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears ok_v for every VAR whose address is taken by a LEA.

**Needs.**  1. every address-taking use of a VAR is a LEA with the VAR as src1.
2. p within max_v (checked).

**Checked by.**  1: line 106-113 (other escapes, e.g. is_lvalue/addrtaken, caught by zh_drop_memory_vars 129). 2: line 112.

**Tried.**  Programs p2.c, p4.c (address passed to call, pointer deref, union/array stores): same, line 113 ran.

**Open.**  LEA via another opcode not examined.

## `zh_drop_memory_vars`

- hash: ac9266903e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears ok_v for VARs that are volatile, lvalue, addr-taken or have no live interval.

**Needs.**  1. a VAR the allocator keeps in memory or volatile must not keep a known half.
2. live intervals are filled when the pass runs.

**Checked by.**  1,2: line 129 (missing interval is treated as dropped, safe).

**Tried.**  p4.c v3 (volatile local): same, 128-130 ran.

**Open.**  Whether live interval flags are final at this pass time was not checked.

## `zh_lookup`

- hash: fb3d7a10f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the recorded mask of a TEMP/VAR if its entry is ok, else ZH_ALL.

**Needs.**  none beyond the types (range-checked, any other vreg type gives ZH_ALL).

**Checked by.**  trivial

**Tried.**  none

**Open.**  Line 142 (VAR branch) never ran: VAR 64-bit single-def values did not appear (141 and 143, the non-TEMP non-VAR fall-through, ran in p1/p2).

## `zh_mask`

- hash: 4cc8d93321
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Known-possible-bits mask of an operand: immediate value, {FFFFFFFF,0} for a non-pair, ALL for a memory pair, else the table entry.

**Needs.**  1. a non-pair operand widened into a 64-bit slot has a zero high word (never a sign fill).
2. immediate value read with its full 64-bit value.
3. an lval pair is not described by its vreg entry.

**Checked by.**  1: comment relies on the front end emitting explicit sign-extending ASSIGN; tested with int/short/signed char widening (p1, p2 g5/g6, p5): matches. 2: irop_get_imm64_ex. 3: line 165.

**Tried.**  p1.c, p2.c, p5.c (signed narrow widened then and/or/xor/shift): same.

**Open.**  Non-pair operand is a signed value fed directly (no explicit ASSIGN) to a pair op in other frontends/yasc paths not examined.

## `zh_known`

- hash: 2dbe763b04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Mask bits of the known-zero halves of an operand.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none

**Open.**  nothing

## `zh_result`

- hash: 4a63d6f3ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Per-word possible-bits mask of a 64-bit result of ASSIGN/ZEXT/AND/OR/XOR/SHL/SHR/SAR, ZH_ALL otherwise.

**Needs.**  1. the op is exactly per-word: AND/OR/XOR bitwise, shifts treated as 64-bit with immediate count.
2. ASSIGN/ZEXT keep the source mask (truncating forms never asked).
3. SAR fill uses source sign bit possibly set.
4. k<0 or non-immediate gives ALL; k>=64 handled.
5. operand entries read are single-def and final (census, caller).

**Checked by.**  1,3,4: lines 193-226. 2: line 191 and caller 528. 5: caller's census (ok_t/ok_v), known open report zero-half64-drops-live-half-in-64bit-merge.

**Tried.**  p1.c, p2.c, p4.c, p5.c: shifts by 0,1,31,32,33,63 on SAR/SHR/SHL, signed/unsigned sources, and/or/xor with signed narrow: same. Lines 214, 220 (k<0, k>=64) never ran (UB anyway).

**Open.**  Shifts by a count held as a 64-bit immediate with high bits; mask of ASSIGN from a non-pair signed source.

## `zh_use_never_reads_hi`

- hash: fc5b62706b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether a use reads at most the low word of the pair vreg: a word-typed operand or a truncating ASSIGN.

**Needs.**  1. an lval use of the vreg reads memory through it, never ignores hi.
2. every other read of both words is detected through irop_needs_pair on the operand.
3. a MAC accumulator use is handled by the caller.

**Checked by.**  1: line 326. 2: lines 328-332. 3: caller lines 593-599.

**Tried.**  p3.c: bool, compare, switch, float/double cast, store, narrow casts, mod/mul/div, builtins on a `k ^ C` pair: same. Lines 327, 331 never ran.

**Open.**  Word-typed operand naming a pair in an op that actually reads both words (a 64-bit op retyped) was not found; not examined for UMAAL/accumulator pairs.

## `zh_use_key`

- hash: 3ebef97f7f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a TEMP/VAR vreg to an index into the use lists or -1.

**Needs.**  none beyond the types

**Checked by.**  trivial; range checks against max_t/max_v

**Tried.**  none

**Open.**  nothing

## `zh_build_uses`

- hash: 3c44094fee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds CSR lists of non-NOP instructions naming each TEMP/VAR in src1, src2 or MAC accumulator.

**Needs.**  1. counting pass and fill pass agree.
2. an instruction is listed once per vreg.
3. every read of a vreg is among src1, src2, accum.

**Checked by.**  1: both passes use the same key calculation. 2: lines 371. 3: the caller also tests the dest vreg of ops via tcc_ir_op_src*; other readers (e.g. dest-as-read for STORE) not listed.

**Tried.**  p1-p5: ran fully, same.

**Open.**  Ops that read through the dest operand (a store address held in dest) are not seen as uses; only matters for pair vregs, which are not addresses.

## `zh_use_ignores_half`

- hash: e771460df9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when use `u` of 64-bit vreg `vreg` never reads the given half (LO/HI), because the emitter's zero-half shortcut for that op skips it; 0 otherwise.

**Needs.**
1. An lvalue use of the vreg reads memory/all words: never "ignores".
2. A word-typed operand naming the pair reads its LOW register, so LO is never ignorable there.
3. A use that names the vreg only in a narrow slot (HI) ignores HI.
4. A narrow destination goes to the mop32 path, which reads everything: return 0.
5. AND/OR/XOR non-immediate: the emitter plan skips the zero half of either source, so 1 is right on both sides.
6. AND/OR/XOR with literal src2: only src1's zero half is skipped; src2/literal-src1 not.
7. ADD/SUB: only src2's HI is replaced by `adc/sbc #0`; src1 or LO is always read.
8. Shifts by literal: src2 is never the pair; HI ignored (s1_hi_zero arm) for all counts; LO ignored only for SHR with count >= 32.
9. Every other op (CMP, MUL, ADC_*, ROR, ASSIGN, STORE, ...) reads both halves: return 0.
10. Emitter arm and this mirror stay in step (the emitter must get the same zero bits: ZH64_S1_*/S2_* set for this use in pass 2).
11. The half is zero (or unread) on every definition of the vreg (caller's single-def condition).

**Checked by.**
1. zero_half64.c: 248-249
2. zero_half64.c: 254-257
3. zero_half64.c: 258-259 (ran 0 times in my programs)
4. zero_half64.c: 265-266 (not reached either)
5. zero_half64.c: 283, arm-thumb-alu.c: plan loop ~l.490-505
6. zero_half64.c: 281-282, arm-thumb-alu.c: ~528-536
7. zero_half64.c: 291-293, arm-thumb-alu.c: HALF_CARRY_IMM0 ~l.518
8. zero_half64.c: 302-309, arm-thumb-alu.c: thumb_emit_shift64_mop s1_hi_zero/hi_needed arms
9. zero_half64.c: 311-312
10. NOTHING beyond the comments: pass 2 bits are set elsewhere (zero_half64.c ~560); I only compared by reading and by output.
11. NOTHING here: the caller's ok_t/def_t test; the multi-def case was report zero-half64-drops-live-half-in-64bit-merge.md, now fixed and closed (verifier).

**Tried.**
10. a1.c, a2.c, b1.c (judge: same, 27-28 of 32 lines): zero-extended u32/u16 and `u32<<32` values as ADD/SUB src2 or src1, with literal src1/src2, vreg on both sides, AND/OR/XOR with vreg and literal, SHL/SHR/SAR by 0, <32, 32, 40, variable counts, truncating and comparing uses, memory stores. All agreed with the hosts.
11. not tried (closed report).

**Open.**  Lines 249 (lval), 257-259 (narrow-only use), 266 (narrow dest) and 282/292/303 in some programs never ran: the narrow/lval cases are weak, the code hardly ran there. No new bug found. Did not review the emitter beyond the arms above (SHR >= 64 and register-count shifts untested).
