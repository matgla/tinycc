# source/opt/ssa/include/opt/ssa/ssa_opt_helpers.h

## `is_imm32`

- hash: de6146da0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-lval IMM32-tagged operand.

**Needs.**  none beyond the types

**Checked by.**  n/a. Note: IMM32 on a 64-bit-btype operand is sign-extended; callers (strength.c: sr_imm_ok) handle it

**Tried.**  nothing (trivial) Ran (verification, Opus): out/v1.c, v2.c, v3.c, judged same.

**Open.**  nothing

## `ssa_op_is_call_barrier`

- hash: 14310ac042
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops carrying CALL, ASM, VLA or NONLOCAL hazard bits (mask = FROM_OP minus the benign bits).

**Needs.**
1. Every op that can clobber memory/registers or re-enter (calls, asm and markers, VLA, setjmp/longjmp/apply) has one of the remaining bits in ir_op_props.
2. The mask is a subtraction from FROM_OP, so a new hazard bit is barrier by default.

**Checked by.**  1: ir_op_props table (op_props.c lines 103-131: CALL, ASM, VLA, NONLOCAL set on those ops); ASM_INPUT/OUTPUT carry IR_HZ_ASM, so ssa_op_is_asm_operand is redundant at cprop.c:441. 2: line 28 mask.

**Tried.**  Read the mask against the bit list; no program (no op found missing the bits). Ran (verification, Opus): out/v1.c, v2.c, v3.c, judged same.

**Open.**  Did not audit every row of ir_op_props for completeness of NONLOCAL on all setjmp-family builtins.

## `ssa_op_is_asm_operand`

- hash: a4225a7b8c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ASM_INPUT / ASM_OUTPUT.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing (trivial) Ran (verification, Opus): out/v1.c, v2.c, v3.c, judged same.

**Open.**  nothing

## `is_i64f64`

- hash: 3e2adc580c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the operand's btype is INT64 or FLOAT64.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing (trivial) Ran (verification, Opus): out/v2.c (64-bit shift chain), judged same.

**Open.**  nothing

## `ssa_op_reads_vreg`

- hash: 71e982c30d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  1 when src1, src2 or the MLA accumulator of q names vreg vr (dest ignored).

**Needs.**
1. Every operand slot read as a value is covered (src1, src2, MLA accum).
2. has_src1/has_src2 are right per op.
3. Ops whose reads sit elsewhere (op4, barrel-shift operand, STORE dest-as-address, lval dest) are not missed by the caller.

**Checked by.**  1: lines 50-58. 2: irop_config. 3: NOTHING in this function; the caller cprop.c:1060 bails on barrel shifts.

**Tried.**  Reading only; STORE's dest-as-address read is the open doubt. No program ran it: verification's out/v1.c-v3.c (single-def locals, a volatile, an address-taken neighbour, 64-bit and double locals, a loop-invariant local) and the pass's own regression tests 280/315 never reach the use scan of ssa:var_to_param_forward (cprop.c:1058). Rework 2026-12-10: the scan runs only for a VAR left unpromoted by SSA construction (ir/ssa.c:700 ssa_var_promotable) with one STORE/ASSIGN def, not address-taken or volatile; the IR dumps show every scalar local promoted before the pass. rw_v1.c (a loop-carried local read before its one def in the loop body) and rw_v2.c (signed char, short, long long, double, _Bool, a struct copy and an array, all loop-carried): same, ssa_op_reads_vreg did not run. Unjudged dumps: _Complex locals are StackLoc slots, not VARs; a local defined after a never-taken read of it in an if (clang -Werror refuses it) is promoted too, also with TCC_DISABLE_PASS=ssa_prom_domdef. A first rw_v2.c read an unwritten array element (its own UB, an o0 that went away once initialised). Third pass 2026-12-10: the VAR that survives SSA unpromoted is an inlined function's narrow parameter. The inliner binds it with a narrow STORE of a non-constant (`V0 <-- T2 [STORE]`, INT16/INT8), which ssa_store_slot_def_pos (ir/ssa.c:96-127) does not count as a definition, so the VAR has no SSA def, only a STORE "nonconst" def, and stays in memory (ssa.c:735-739). var_collect_facts counts that STORE as its one def and v2pf_forward_one runs the use scan (the -O1 dump shows the STORE NOPed and the LOADs turned into ASSIGNs of the stored TEMP). out/rw3a.c (short/signed char and unsigned short/unsigned char parameters of an inlined helper read in two branches, explicit casts at the call) and out/rw3b.c (the same bound from wider int, unsigned and long long values by implicit conversion, so the truncation must be in the forwarded value): same, 8 of 11 lines ran (not 55-58, the MLA accumulator), correct output at every level.

**Open.**  Lines 55-58 (an MLA accumulator naming the VAR) did not run. Whether any op reads a vreg through its dest (STORE with lval dest) or op4 and reaches the cprop.c:1058 caller stays untested.

## `is_temp_vreg`

- hash: 8025597114
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the operand carries a TEMP-type vreg (says nothing about def_count).

**Needs.**  none beyond the types

**Checked by.**  n/a. fold.c: fold_single_def_temp adds def_count==1 where it matters

**Tried.**  nothing (trivial) Ran (verification, Opus): out/v2.c, v3.c (bitfield constant, shift chains), judged same.

**Open.**  nothing

## `is_value_dest`

- hash: 6300ae91fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-lval operand with any vreg.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing (trivial) Ran (verification, Opus): out/v1.c, v2.c, v3.c, judged same.

**Open.**  nothing

## `is_power_of_2_shift`

- hash: ac0199cd67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and sets *shift = log2(v) iff v is a nonzero power of two.

**Needs.**
1. v != 0 and v has one bit set.
2. Loop terminates and *shift is exact.

**Checked by.**  1: line 79. 2: for v a power of two the loop ends at the set bit (s<=31).

**Tried.**  Reasoned for v=0x80000000: v>>31==1, shift 31, correct; sign handling is the caller's (strength.c sr_imm_ok). Ran (verification, Opus): out/v1.c (x*8u, x/16u, x%32u: 8 of 8 lines), judged same.

**Open.**  nothing

## `ssa_cprop_imm_for_use`

- hash: ffcc34d0ae
- status: draft
- report: dead-loop-guarded-narrow-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies imm, clears is_lval, and takes btype and is_unsigned from the use operand.

**Needs.**
1. The immediate value, held as imm32, is the correct value at the use's width and signedness (the defining ASSIGN's value truncated/extended as the use sees it).
2. The use is not lval (callers test !s.is_lval).
3. Tag/payload still valid when btype changes (IMM32 with INT64 btype is read sign-extended).

**Checked by.**  2: callers (cprop.c:168 etc, dead_loop.c:450). 1 and 3: NOTHING in this function; dead_loop.c only calls it when adopt_width. The open report dead-loop-guarded-narrow-store.md covers the missing-width case on the dead_loop path.

**Tried.**  No program: the cprop.c path forwards from an ASSIGN whose dest vreg has the use's width in ordinary C, so the width mismatch is not reachable by ordinary conversions; I did not find one. Ran (verification, Opus): out/v1.c (6 of 6 lines), judged same.

**Open.**  Unsigned 32-bit constant forwarded into a use with INT64 btype (sign vs zero extension) not tried.

## `ssa_cprop_imm_other_operand_const`

- hash: 9111063002
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the operand opposite to src_slot is the vreg old_vr itself or a non-lval immediate.

**Needs.**
1. src_slot 1 means the use is in src1, so the other is src2; slot 2 the reverse.
2. A non-lval immediate means a value known at compile time.

**Checked by.**  1: line 105 (src_slot==1 picks src2), correct; callers cprop.c:114,117,128 pass 1/1/2. 2: irop_is_immediate && !is_lval. Note CMP with old_vr only in src2 is not gated (cprop.c:113 gates src1 only); not a miscompile, only a missed gate on a folding heuristic.

**Tried.**  Reading only. Ran (verification, Opus): out/v1.c, v3.c (4 of 5 lines; 107 not reached), judged same.

**Open.**  Whether irop_is_immediate includes SYMREF (an address constant) and whether that matters for the gate.
