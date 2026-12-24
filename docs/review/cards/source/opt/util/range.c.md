# source/opt/util/range.c

## `ir_q_reads_through`

- hash: ba944760e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 if a source operand is an lvalue or llocal, i.e. the instruction reads memory through it.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  No program can run it (verification, claude-opus-5-5): it is called only from ir_q_instr_hazards lines 39-41 under `mask & IR_HZ_SRC_LVAL`, and every caller's mask clears IR_HZ_SRC_LVAL (licm.c:126, cmp_expr_fold.c:92, xform.c:23/41, umaal_fusion.c:91, dup_diamond.c:223 allow set, gvn.c:1364, expr_equal.c:125, deref_indexed.c:193, fold.c:1165, load_combine.c:288, ptr_store_dse.c:346; mem_ssa.c, load_sink.c, vrp.c, loop_unroll.c and iv_strength_reduction.c masks never set it). a.c, b.c, v1.c: did not run.

**Open.**  unreachable: dead in the current tree (rework 2026-12-10, claude-opus-5-5, every ir_q_hazards/ir_q_hazards_except/ir_range_safe*/ir_range_first_hazard* call in source/ checked again: none has IR_HZ_SRC_LVAL in its mask, so range.c:39-42 never call it); whoever first asks for IR_HZ_SRC_LVAL runs it untested.

## `ir_q_instr_hazards`

- hash: 356bed649a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes the per-instruction hazard bits (JOIN, DEST_LVAL, DEST_STACKOFF, SRC_LVAL, VOLATILE) requested by mask.

**Needs.**
1. JOIN: every entry into q is flagged is_jump_target (hidden entries included).
2. DEST_LVAL/DEST_STACKOFF reflect every op that writes through or to its dest; ops with no dest have none.
3. SRC_LVAL covers every operand slot that reads memory, including slot 3.
4. operand_base+3 is inside the pool for ops with IROP_A_SLOT3.
5. VOLATILE comes from tcc_ir_instr_access_is_volatile.

**Checked by.**
1. line 27 (flag set by whoever marks is_jump_target; not re-derived here).
2. lines 29-35; tcc_ir_op_get_dest bounds-checks the pool.
3. lines 39-41 via ir_q_reads_through.
4. NOTHING (line 41 indexes the pool unchecked; relies on ops with SLOT3 always emitting 4 operands).
5. line 44.
Lines 39-42 (items 3, 4) never run: no caller's mask contains IR_HZ_SRC_LVAL (see ir_q_reads_through).

**Tried.**  For 4: reasoned only; the pool is built with the op's operand count, no program can make it short. Programs a.c (LICM / address-taken local written directly in a loop, volatile loop) and b.c (pure-call CSE across a join and a conditional store) judged same.

**Open.**  Whether the dest of an op that also reads through its dest (read-modify-write) is counted as SRC_LVAL: not looked at. Which passes mask out SRC_LVAL deliberately (LICM) was not audited.

## `ir_q_hazards`

- hash: ee89033f72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the hazard bits of one instruction: opcode-property bits plus, if the mask asks, the per-instruction bits, all masked.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `ir_q_hazards_except`

- hash: 942b52cef1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Like ir_q_hazards, but opcode-property bits are dropped when the op is in the except set; instruction bits are never excepted.

**Needs.**
1. except lists only ops whose opcode bits are harmless for the caller.
2. Per-instruction bits (JOIN, DEST_*, SRC_LVAL, VOLATILE) are still wanted although except names the op.

**Checked by.**
1. callers (licm.c, umaal_fusion.c) build the set with IR_LEGACY_GAP_OPS; not checked here.
2. line 60-61: instruction bits are always added.

**Tried.**  a.c exercised it through LICM: same.

**Open.**  Callers' except sets not audited.

## `ir_range_first_hazard_except`

- hash: e128fdd4c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the first index in the open range (lo,hi) with a hazard of mask (except-set ops exempt), hi if JOIN_END is asked and hi is a jump target, -1 if none, lo if the range is inverted.

**Needs.**
1. Instructions strictly between lo and hi are all examined.
2. A jump target at hi is reported only when asked, and an entry into lo itself is not a hazard.
3. An inverted range is a hazard.
4. hi is a valid index (line 74 reads compact_instructions[hi]).

**Checked by.**
1. loop lines 69-73.
2. line 71 strips JOIN_END, line 74 tests it; lo as a target is correct since the range starts after lo.
3. line 67-68.
4. NOTHING here (callers; hi==next_instruction_index would read past the end only if a caller passes it).

**Tried.**  For 4: reasoned from callers' code only. a.c, b.c and v1.c judged same; lines 68, 71-72 and 75 ran in none of them.

**Open.**  hi == lo with JOIN_END: returns -1 (hi>lo required), so a jump target on lo is not reported; intended but a caller needing it would be wrong. Not checked per caller.

## `ir_range_first_hazard`

- hash: 917cc15991
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls ir_range_first_hazard_except with the empty op set.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `ir_bb_next`

- hash: 63b820a2f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the index of the next non-NOP instruction after i in the same basic block, or -1 if i ends the block, a jump target intervenes (NOPs included), or limit is reached.

**Needs.**
1. If i ends a block (branch, no-fallthrough, returns-twice, may-branch) there is no successor.
2. Any jump target in (i, j] ends the block, even a NOP one.
3. i itself being a jump target is fine.

**Checked by.**
1. line 86. 2. lines 91-92 before the NOP test. 3. not tested, correct.

**Tried.**  Read only. No program can reach it (verification, claude-opus-5-5): nothing in source/ calls ir_bb_next; the only mention is the usage comment in opt_range.h:59.

**Open.**  unreachable: no caller in source/ (rework 2026-12-10, claude-opus-5-5: `grep -rn 'ir_bb_next *('` finds only the definition range.c:84, the prototype opt_range.h:62 and the usage comment opt_range.h:59); dead code, no caller to audit.

## `ir_bb_prev`

- hash: f6c78c0e94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the previous non-NOP instruction before i in the same block, or -1 if i or an instruction between is a jump target, or the predecessor ends a block, or limit is reached.

**Needs.**
1. A jump target at i or at any skipped NOP stops the walk.
2. A predecessor that ends a block (including a call that may branch / returns twice) is not a fall-through predecessor.
3. j itself being a jump target is fine.

**Checked by.**
1. line 104 tests j+1 each step (j+1 == i first). 2. line 108. 3. correct as written.

**Tried.**  b.c reached pure_call_cse across a join (ir_bb_prev did not run). v1.c (verification, claude-opus-5-5: two calls of a pure / const function with the same argument in one block, with an unrelated op, a store through a pointer and a global store between) ran 6 of 9 lines (not 105-107, 110: no jump target or NOP in the walked window): same.

**Open.**  Callers' use of the result (pcse_instr_clean) not audited.
