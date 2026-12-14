# source/opt/flat/scalar/const_aggregate.c

## `tcc_ir_opt_const_aggregate_fold`

- hash: 0af872fe6f
- status: draft
- report: const-agg-fold-ignores-longjmp-edge.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  In a call-containing body without computed jumps, switch, asm, VLA, setjmp op or nested frame, it tracks the constant held by 8-byte frame slots whose object address never escapes, and replaces a `__aeabi_dadd`/`__aeabi_dsub` call whose two arguments are constants (immediates, or temps loaded from a known slot or produced by an earlier fold) by an ASSIGN of the host-computed double.

**Needs.**
1. No control-flow edge is hidden from the CFG (IJUMP, switch, asm goto, setjmp/longjmp second return, labels).
2. Every JUMP/JUMPIF target is in range and every join merges all predecessors (back edges give unknown).
3. A slot is tracked only if no pointer to its object escapes (every use of an address value other than a tracked-temp def or a memcpy/memmove source counts).
4. The address temps (single-def, `LEA`/`ADD imm`/copy chain) really hold that root and offset at every use.
5. Every write to a tracked slot (any width, direct or through a tracked temp) updates or invalidates every overlapping slot.
6. A recorded temp constant is dropped when the temp is redefined.
7. The constant of a store (64-bit immediate or temp) is the full 64 bits.
8. The folded value equals the runtime soft-float result (rounding, NaN bits).
9. Values in volatile slots are not assumed (the value after longjmp is defined).
10. The call is really `__aeabi_dadd/dsub` and its parameters are the first two.

**Checked by.**
1. lines 148-163 (IJUMP, SETJMP op, INLINE_ASM, SWITCH_*, chain ops); plain-call `setjmp` / `longjmp` second return: NOTHING (report).
2. lines 164-169 (range), 453-470 and 489-529 (merge; has_back_pred resets at 491).
3. lines 290-353 (Pass B), 413-425 (Pass C filter).
4. lines 194-246 (def_count > 1 clears has_off); a copy made from a temp before its second def keeps has_off: NOTHING (not reachable from source I found).
5. lines 637-650 (overlap loop; ssize 4 for narrow stores covers the neighbours).
6. line 656-667 clears tck on other defs, but the LOAD branch (609) and the dadd branch (588) leave via `goto save` without clearing: NOTHING (a temp redefined in straight line without a label is not produced by the front end that I saw).
7. lines 626-634 (`tcc_ir_op_src1_imm`; 64-bit immediates stayed right in c4.c, b3.c).
8. line 571 host double arithmetic: NOTHING for NaN payload/sign (x86 host gives the negative default NaN for inf-inf, ARM soft-float the positive one); rounding mode assumed to nearest.
9. NOTHING (hit: report).
10. lines 94-109 (name), 542-543 (param operands).

**Tried.**
- 2/8 NaN: not run (hosts disagree about NaN sign, the judge would call it unclean).
- 4: diamonds, ternaries on doubles, loops (for, goto, do-while), switch, noreturn call in an arm, pointer to members: c1-c3, t1, t2, e1, all "same" with folds running (lines 569-586).
- 5: union halves stored through narrower stores, 64-bit stores of integer immediates (0xFFFFFFFF, 0x80000000, -1, 5): c4.c "same".
- 3: escape through clobber(&u), struct returns, memcpy dest/source: a1.c, e1.c, b1.c, f1.c "same" (the pass bails with no candidate).
- 6: call results stored through a pointer, conversions: f1.c "same".

**Open.**  Whole function read. A copy of a multi-def address temp made before its second def (line 229), the NaN sign of a folded dadd/dsub, and the stale temp constant after `goto save` (lines 588, 609) are not shown by a program. Plain `setjmp` as the only returns-twice: hit s1.c, s2.c.

## `caf_is_noreturn_call`

- hash: a7fd35afd5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when instruction i is a FUNCCALL whose callee is known noreturn.

**Needs.**  1. i is in range and a direct call (indirect call -> NULL sym -> 0).
2. A 1 means control never falls through to i+1.

**Checked by.**  1. lines 64-65 (op test), tcc_ir_op_src1_sym returns NULL for indirect calls and tcc_ir_callee_is_noreturn(NULL)=0 (dce.c: tcc_ir_callee_is_noreturn).
2. dce.c: tcc_ir_callee_is_noreturn (func_noreturn attribute, or undefined library abort/exit/_Exit/quick_exit); a noreturn function that returns is UB.

**Tried.**  a3.c (abort() before a join label): runs the function, no difference at any level.

**Open.**  nothing

## `caf_is_terminator`

- hash: 448b3e7539
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when instruction i never falls through to i+1 (JUMP, RETURN*, TRAP or noreturn call).

**Needs.**  1. A 1 means no fall-through edge from i to i+1; a 0 is always safe (only adds a join edge).
2. Conditional jumps (JUMPIF) must not be counted as terminators.

**Checked by.**  1. lines 72-75; callers use it at 468 (need_save) and 499 (join merge), where a false 1 would drop the fall-through predecessor.
2. line 72 lists only unconditional JUMP; JUMPIF is absent.

**Tried.**  a3.c: noreturn call before join label ran, same.

**Open.**  Other no-fall-through ops (e.g. asm goto, switch jump table op, longjmp-like builtin_trap) are not listed; that only loses precision. The returns-twice report (const-agg-fold-ignores-longjmp-edge.md) is in the caller, not here.

## `caf_is_mem_call`

- hash: c8e9ec5dfe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the call at call_idx is to a memcpy/memmove-family library helper.

**Needs.**  1. Only a library helper (not a user function of the same name) matches.
2. Parameter index 1 of such a call is the read-only source (caller's job to pick the index).

**Checked by.**  1. ir_opt_helper_table_name (purity.c) returns NULL for functions of this unit; lines 85-90.
2. caller at line 304-312 only asks for PARAM_IDX == 1; true for memcpy, memmove and the __aeabi_ variants.

**Tried.**  a1.c, a2.c: memcpy from a local double array / scalar, same at all levels.

**Open.**  Lines 83, 86, 89 never ran in my programs (non-call, NULL sym, non-table name); call id match in the caller (first FUNCCALL with equal id after the param) not examined.

## `caf_dop`

- hash: ba9ac201c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for a FUNCCALLVAL to __aeabi_dadd, 2 for __aeabi_dsub, else 0.

**Needs.**  1. none beyond the types

**Checked by.**  1. none beyond the types

**Tried.**  a3.c: dadd call ran, folded correctly.

**Open.**  nothing

## `caf_resolve_lval`

- hash: cad09e284d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resolves an lval operand to (offset, root): a direct local stack slot, or a tracked address temp; returns 0 otherwise.

**Needs.**  1. Only a real dereference (is_lval) is resolved.
2. A direct StackLoc offset is a local frame slot with no vreg.
3. A temp is resolved only when ta[p] has a unique tracked def (def_count handled by the address-collection pass).
4. Offsets from different forms (direct vs LEA root) of one slot agree.

**Checked by.**  1. line 119.
2. line 121.
3. lines 127-130 check range and has_off; single-def is enforced in the caller's Pass A (not in this function).
4. NOTHING here; caller Pass C merges roots per offset (cand_root).

**Tried.**  a3.c (struct of two doubles via direct and LEA access, join label): same at all levels.

**Open.**  Pass A def_count handling and overlapping partial-width stores were not attacked; not in this group.
