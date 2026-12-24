# source/opt/util/xform.c

## `ir_xform_range_preserves_memory`

- hash: d9a1a39a17
- status: draft
- report: mla-fusion-accum-written-between.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when no instruction strictly between lo and hi writes memory, is a jump target, is volatile, a trap/return/branch/asm/call/VLA/nonlocal op, or stores through a dest operand, and hi is not a jump target (deny by default via ir_range_safe).

**Needs.**
1. Every op that can write memory is in the mask: STORE*, BLOCK_COPY, CALLARG_STACK, INIT_CHAIN_SLOT (MEM_WRITE); calls, asm, setjmp/longjmp family (own bits).
2. A store through a destination operand of a non-store op is caught (DEST_LVAL, DEST_STACKOFF).
3. No jump target in (lo, hi), NOP ones included, and none at hi.
4. Volatile accesses and control transfers in between are caught (VOLATILE, BRANCH, RETURN, TRAP).
5. hi < lo is not "safe".
6. The dropped classes (MEM_READ, SRC_LVAL, FLAGS_*, CALL_PARAM, CALL_SEQ, UPDATES_SRC, HINT) really cannot write memory.
7. (Callers) the function is asked for every operand whose value lives in memory, including an address-taken variable named by vreg without an lvalue.

**Checked by.**
1. range.c ir_q_hazards via op_props.c rows 107-121 (MEM_WRITE), 103-104 (CALL), 130-141 (ASM, NONLOCAL).
2. range.c ir_q_instr_hazards, DEST_LVAL / DEST_STACKOFF block.
3. range.c ir_range_first_hazard_except loop (JOIN, k in (lo,hi)) and the JOIN_END line after it.
4. op_props.c rows 92-98 plus VOLATILE in ir_q_instr_hazards.
5. range.c ir_range_first_hazard_except, `if (hi < lo) return lo`.
6. Reading op_props.c only: CALL_PARAM/CALL_SEQ ops only set up registers; CALLARG_STACK carries MEM_WRITE itself, so it still counts. LOAD_POSTINC updates a pointer register, not memory.
7. NOTHING in this function: it is the callers' job. gens_fusion.c:310 asks only when ir_xform_operand_reads_memory(accum_op), which is false for an address-taken PARAM named by vreg.

**Tried.**
7. b1.c: `int m=a*b; setp(&acc,100); return m+acc;` with acc a parameter whose address is taken. O2/Os print 17, want 112: the flat mla fusion reads acc at the MUL. Known: docs/bugs/mla-fusion-accum-written-between.md; the fault is in the caller (gens_fusion.c:310 never asks), and this function does not run for b1.c (gdb breakpoint, -O1/-O2/-Os: never hit).
1, 3. out/c1.c (Opus verification): address-taken PARAM multiplicands with a call / a store between MUL and ADD (`setp(&a,7); m=a*b; *q=3; return c+m;`) reach it from mla_source_holds (ssa_opt_arm.c:58): same, 2 of 2 lines ran.

**Open.**  The function itself is 12 lines and looks right. The judge reached 0 of 2 lines in all 8 of Sonnet's programs (fold.c AND-fold with lval source, MLA with memory operands, FMA with a loaded operand, addrtaken narrow source); only out/c1.c (added in verification, via the SSA MLA fusion) runs it. The weak spot is the callers, not the mask. Not looked at: whether LOAD_POSTINC on an address-taken pointer variable matters (UPDATES_SRC dropped), nothing else.

## `ir_xform_same_block`

- hash: 454ea0afaa
- status: draft
- report: mla-fusion-loop-join-between.md, rotate-fusion-crosses-jump-target.md, rmw-byte-clear-run-crosses-jump-target.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when no control hazard that is still in its mask lies in the range: JUMP/JUMPIF and the other IR_HZ_* bits not listed (an inverted range counts as 1). Calls, memory reads/writes, flags, volatile and lvalue/STACKOFF operands (not_control, lines 20-23), joins, returns, traps, asm and nonlocal (legacy gap, 27-28) and IJUMP/SWITCH_TABLE (29) are NOT looked at; it does not look at jump targets, so "same block" is a name only. (Opus: corrected; the draft said calls, memory, flags, volatile and lvalue operands were rejected, which line 20-23 contradict.)

**Needs.**
1. No jump target in (from, to) (NOPs included), else another path enters mid-range.
2. to itself is not a jump target (a path that skips `from` reaches `to`).
3. No JUMP/JUMPIF/IJUMP/SWITCH_TABLE in the range.
4. No call, memory read/write, volatile, lvalue/STACKOFF operand, flags set/read in the range.
5. from <= to; an inverted range must not be accepted as "one block".
6. No asm/setjmp/nonlocal hazard in the range (asm and NONLOCAL are masked out, the setjmp call itself is a CALL).

**Checked by.**
1. NOTHING (op_props.h IR_HZ_JOIN is removed from the mask at xform.c:27-28 via IR_LEGACY_GAP_HZ)
2. NOTHING (IR_HZ_JOIN_END masked out at xform.c:27)
3. xform.c:26-29 (IR_HZ_BRANCH stays in the mask; IJUMP and SWITCH_TABLE are excepted via the op set, xform.c:29, so those two are NOT checked)
4. xform.c:20-23 are removed from the mask on purpose ("the caller's business"); the remaining hazards are checked; the caller decides the rest
5. NOTHING (xform.c:24-25 returns 1 for to < from by design)
6. NOTHING (xform.c:27-28 masks IR_HZ_ASM, IR_HZ_NONLOCAL, IR_HZ_RETURN, IR_HZ_TRAP)

**Tried.**
- 1/2: loop-invariant `q = p+1` used in a loop while `p` moves (out/a1.c, a2.c): indexed_chain / disp not fused, guarded by the callers' du single-def checks; same.
- 1/2: ternaries into a register var to reach store_inplace_arith with the STORE as a join (out/b1.c, b2.c): the ternary always puts ASSIGN+JMP between, so the arith is not followed directly by the join; same. Not reached.
- The join gap is already reported for MLA, rotate and rmw_byte_clear; I did not reproduce it.

**Open.**
- The other callers (disp.c:110, indexed_chain.c:83, gens_fusion.c:698/732, store_inplace_arith.c:59) were attacked only with the two program shapes above; the code hardly ran in the fusing paths. No new miscompile found.
- IJUMP/SWITCH_TABLE gap (condition 3) and asm/setjmp gap (6) not tried with a program.
