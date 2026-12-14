# source/opt/ra/return_sink.c

## `rs_block`

- hash: f2bfafd0b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  For a block `[C <- S;] T <- C; RETURNVALUE T` it turns each predecessor's `JUMP` after `C <- x` into `RETURNVALUE x`, drops the copies that become dead, and returns x straight from the block when a single fallthrough arm is its only entry.

**Needs.**
1. The block is only copy/assign ops and the RETURNVALUE, with an int-typed plain carrier chain (no volatile, no sym, no 64-bit).
2. A rewritten arm's value is exactly what the block would have returned: width and signedness of C, of the copy and of the return agree, and x is unchanged between the arm's definition and the return.
3. A copy is removed only if nothing else reads the carrier (not read elsewhere, not addrtaken, not volatile).
4. Every way into the block is counted: CFG preds, fallthrough, label address, asm goto, switch table, and the function entry for b == 0.
5. The jump turned into a return is an unconditional JUMP that really ends its block, and nothing jumps into the middle of the arm (j or the NOPs before it).
6. When all arms return (left == 0) nothing else reaches the block, so its read of the carrier can go.
7. The fallthrough rewrite applies only when the fall arm is the sole remaining entry.

**Checked by.**
1. 226, 230, 238, 242, 250 (the volatile check also keeps functions with any volatile access out)
2. 160-166, 174-195 (same-width test, imm range, x defined at the instruction right before the copy)
3. 250, 255 (reads == 1, rs_shared_var)
4. 258, 265, 297 (hidden_entries, b != 0); computed-goto edges: the CFG's IJMP edges count as preds (see Tried); function entry for the fall rewrite: no fall pred exists for b == 0, so 303 cannot fire there. NOTHING for a setjmp re-entry (not guarded here; not shown to matter).
5. 273, 275 (is_jump_target), 204 (NOPs that are targets)
6. 297
7. 303

**Tried.**
- 4: out/b1-b5.c, e2.c: computed goto into the return block with the fall arm. In e2 the fall rewrite did not fire, because the IJMP edge is a CFG pred (left == 2): guarded by the CFG, not by line 258.
- 2: out/a2.c, c1.c, f1.c, g1.c: 12 narrow and mixed combinations of carrier and return type (signed/unsigned char, short, _Bool, int), constants out of range, SETIF values, vreg arms; all same.
- 3: a3.c: carrier address taken and written through a pointer, read in another path; same.
- 5, 6: d1.c (return block first, every arm a `goto L`), h1.c (loops, break/continue into a shared return); line 298 ran, same.
- 1: a function with a volatile global access makes the block bail out at 250 (every operand is then volatile by default): such programs prove nothing.

**Open.**  Line 299 (left == 0 with a copy) and 306 (fall with a copy) never ran in my programs, and neither did the non-SSA (VAR carrier with a copy) fall path without a computed goto. 268-269 (preds with no instruction) never ran. A setjmp re-entry into the return block was not tried. 17 programs were used.

## `rs_plain`

- hash: 7a1ef458a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Nonzero for a symbol-free immediate, or a symbol-free non-complex vreg read as a value.
**Needs.**  none beyond the types
**Checked by.**  trivial
**Tried.**  nothing (a "no" is always safe; "yes" is re-checked by callers' width and defining-op tests)
**Open.**  nothing

## `rs_int_btype`

- hash: 2f74f6da4e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Nonzero for INT8, INT16, INT32 btypes.
**Needs.**  none beyond the types
**Checked by.**  trivial
**Tried.**  nothing
**Open.**  nothing

## `rs_same_width`

- hash: 66057e8fe1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Equal btype, and equal signedness unless the type is a word.
**Needs.**  none beyond the types (a "no" is always safe)
**Checked by.**  trivial
**Tried.**  b1.c (signed/unsigned char, short, bool, word returns): same.
**Open.**  nothing

## `rs_fits`

- hash: a9ad849944
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether v is representable in o's btype/signedness (word: INT32_MIN..UINT32_MAX).
**Needs.**  none beyond the types (a "no" is always safe; a wrong "yes" would return an unextended constant)
**Checked by.**  trivial table lookup; bounds are correct for 8/16/32.
**Tried.**  b1.c constants -100, 200, -30000, 65535, 4000000000u at each width: same.
**Open.**  nothing

## `rs_reads`

- hash: 051a8d8d4a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts non-NOP instructions that read vreg (as src1, src2, accumulator, or as a non-defining dest such as a store through it), and records the last one's index.
**Needs.**
1. Every read form of the vreg is an operand in the pool (dest/src1/src2/accum).
2. The count only gates dead-copy removal on arms that already return by themselves.
**Checked by.**
1. NOTHING for readers outside the operand pool (inline-asm operands, if kept elsewhere); not exploitable: a miscount only makes carrier_private true, and the dead_copy / return rewrite acts only on arms that now return, so no later reader of C can run after them.
2. ra_return_sink / rs_block: arms rewritten to RETURNVALUE.
**Tried.**  b2.c (volatile, address-taken, loop, chain): same. Not tried: asm reader (argued harmless above).
**Open.**  asm operand storage not inspected.

## `rs_var_info`

- hash: 2fd68c44a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The VAR live interval of vreg, or NULL when not a VAR or out of range.
**Needs.**  none beyond the types
**Checked by.**  bounds test at line 119.
**Tried.**  nothing
**Open.**  nothing

## `rs_volatile_var`

- hash: 1abf8c668e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vreg is a VAR whose interval is marked volatile.
**Needs.**  none beyond the types (NULL info → "not volatile", unsafe only if a volatile VAR lacks an interval)
**Checked by.**  trivial; the other volatile test is tcc_ir_access_is_volatile at line 250.
**Tried.**  b2.c `volatile int r` carrier: same.
**Open.**  VAR with out-of-range position treated as non-volatile (unlikely).

## `rs_shared_var`

- hash: cd9ab67d45
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a VAR that is volatile, address-taken, or lacks interval info; false for non-VAR vregs.
**Needs.**  none beyond the types (conservative: unknown VAR → shared)
**Checked by.**  trivial
**Tried.**  b2.c address-taken carrier: same, but b2 never reached lines 132-133 (its carrier is not a VAR by then: line 131 returned); a1/a3/a4/a5/a6 ran 132-133 (VAR carriers), same.
**Open.**  nothing

## `rs_arm_value`

- hash: b46ce31736
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For arm copy `p: C <- x`, gives an operand to return directly in place of the chain C -> (T) -> return; 0 if the chain could change the value.
**Needs.**
1. p is an ASSIGN/STORE defining the carrier from a plain x.
2. Widths: C read at one width W, written at W or word; copy out keeps W or widens.
3. Immediate: fits W and d, not 64-bit; returned as word imm.
4. Vreg: int-typed, defined by the instruction right before p, no jump target between.
5. Narrow chain only for SETIF 0/1; word chain only when all word.
**Checked by.**
1. lines 150-154.
2. lines 160-162.
3. lines 165-167 (rs_fits for both W and d).
4. lines 174-186 (k scan, is_jump_target checks at 177/179).
5. lines 189-196.
**Tried.**  b1.c (every narrow width, bool, signed/unsigned, word 4000000000u), a6.c/a2.c (call-defined x, constants), b2.c (loop zero-trip `r = i`, chain through t = r): same; no hit.
**Open.**  x whose defining op writes through a different btype than its use (int8 sd with int32 x) not constructed.

## `rs_copy_before`

- hash: 88aa9e995c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the last non-NOP instruction before j in the block, or -1 if a jump-target NOP intervenes or none.
**Needs.**
1. No path enters between the returned instruction and j.
**Checked by.**
1. line 204 (is_jump_target on skipped NOPs); caller checks jq->is_jump_target for j itself (line 275).
**Tried.**  b1.c/b2.c/c1.c: ran lines 203-208 apart from 205 (a6.c ran it without 204-206): same.
**Open.**  The returned instruction itself may be a jump target; harmless (the copy still runs on that path) and rs_arm_value's sq check covers x.

## `rs_all_nop`

- hash: 3e8bf479e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when every instruction of the block is a NOP.
**Needs.**  none beyond the types
**Checked by.**  trivial; the "nothing enters" half is the caller's num_preds==0 and !hidden_entries.
**Tried.**  out/c1.c (verification): ra:branch_thread empties the `if (!ok)` join, leaving a NOP block nothing enters that falls into the return block; lines 211-216 ran except 215 (returned 1, the pred skipped), same at every -O.
**Open.**  nothing

## `ra_return_sink`

- hash: 7b54291979
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns `C <- x; JMP L` into `RETURNVALUE x` when L only copies/returns C, deletes the dead copies, and may NOP the return block.
**Needs.**
1. Every way into L is counted (CFG preds + hidden entries).
2. The `left==1` fallthrough rewrite removes the carrier write for the only entry.
3. NOP-ing the return block needs nothing to reach it.
4. Block 0 as return block has an implicit entry.
**Checked by.**
1. a5/a6 showed the CFG has an edge for an IJMP into a labelled block (left counted it), so the left==1 rewrite did not fire with a computed-goto entry. Guard at 258/265/297 for the other uses.
2. line 303 has no `!hidden_entries` test: NOTHING in the code itself; the CFG edge covers it in a6.c.
3. line 297: left == 0, b != 0, !hidden_entries.
4. NOTHING for b != 0 on the left==1 path (line 303); no program reaches a return block that is block 0 with a fall pred.
**Tried.**  a1, a3-a6 (label address and asm-free computed goto into the return block, with constant and call-defined arms): same; b1/b2 widths, volatile, address-taken, loop: same. Verification judged all 8 (a3 too) plus c1.c (dead NOP pred of the return block): all same.
**Open.**  Switch-table or setjmp entries not tried; block-0 return block unreachable by construction in C as far as I could see.
