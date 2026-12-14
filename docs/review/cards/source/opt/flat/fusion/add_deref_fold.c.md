# source/opt/flat/fusion/add_deref_fold.c

## `tcc_ir_opt_add_deref_fold`

- hash: 812c37d34e
- status: draft
- report: wide-param-home-overlaps-live-param.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns a single-use `T = base + #imm` (imm 0..4095, base a PARAM or a TEMP copy of one) whose only use is a deref
into `T = LOAD_INDEXED [base, #imm]` at the ADD, and drops the deref on the use.

**Needs.**
1. T is a TEMP with exactly one use, and that use is a deref (not a store target, not the address itself).
2. base is a register value, not a local, an llocal or an lval (`*T + imm`).
3. Memory at base+imm holds the same value at the ADD as at the use: no store, call, or jump between them, and no other
   memory-writing op (BLOCK_COPY, INLINE_ASM, ASM_OUTPUT, SETJMP/LONGJMP, VLA ops, atomics).
4. The use is reached from the ADD only through the straight line (no label that another path enters, no jump out
   such that the use runs again with another memory state).
5. Peep-through: the TEMP base is an ASSIGN copy of a PARAM and the PARAM still holds that value at the ADD (no redefinition
   between the copy and the ADD, by any op including those that update a source operand, and no label in between).
6. The load width, signedness and volatility/access marks are the deref's, not the ADD temp's; 64-bit, struct and complex
   are left out (LDRD alignment, one register).
7. The load's value class (int, float) matches the use; the deref operand is cleared on the use and the instruction still
   reads T with the right width.
8. Position: imm is read as 32-bit and range 0..4095 matches the Thumb-2 12-bit offset; a negative or huge imm is skipped.

**Checked by.**
1. line 122 (du uses == 1), 128-149 (use found, `use_is_deref`); a STORE dest use gives use_is_deref 0 and is skipped.
2. lines 52-56 (local, llocal, lval).
3. lines 153-166 (JUMP/JUMPIF), 170-184 (STORE, STORE_INDEXED, STORE_POSTINC, FUNCCALLVAL, FUNCCALLVOID). BLOCK_COPY, INLINE_ASM,
   ASM_OUTPUT, SETJMP/LONGJMP, VLA ops, IJUMP/SWITCH_TABLE: NOTHING. In practice the pass runs once, early (function_pipeline.c
   run_opt_pipeline), where struct copies are already loads and stores, and the only gaps come from one expression's operand order.
4. lines 153-166 for the two jump ops only; IJUMP, SWITCH_TABLE, labels entered from outside the range: NOTHING.
5. lines 71-89 (scan stops at jump/store/call), 103-114 (redefinition of the PARAM by a dest). LOAD_POSTINC / BFI-style ops that
   update a source operand: NOTHING (LOAD_POSTINC is only made after register allocation, regalloc_post.c:1853, so not present
   here). A label between copy and ADD: NOTHING.
6. lines 186-211 (btype, 64-bit/struct/complex, is_unsigned), 217-218 (access marks).
7. NOTHING for the class of the temp (it keeps the ADD temp's vreg with the new btype); float, bool, pointer members tried.
8. lines 46-48.

**Tried.**
- 3: struct copies and memcpy between an address and its use (c1.c): the ADD is a VAR (`int *q = p + 1`) so not a candidate; the copy
  is already stores at this stage. Asm that stores in a statement expression between the ADD and the read (i1.c): hosts read first,
  tcc -O0 reads last (verdict "o0", unspecified order), no fold difference to see.
- 3/4: loops with a store through an alias after the use (a1.c, g1.c): disp fusion makes the load before this pass; "same".
- 5: copy of PARAM then `p++`/`p += k` and uses through the copy (b1.c, g2.c): the redefinition is a STORE so the backward scan
  stops; lines 106-110 (a redefinition between copy and ADD) never ran: weak.
- 6: signed/unsigned char, short, bool, float, double, pointer, long long widened members into a VAR (f1.c, e1.c, e2.c): "same"
  with 91 of 132 lines run, the sign and width conditions held.
- 1: single-use dest with the use as a compare, shift, divide and modulo operand (e2.c): "same".

**Open.**  Lines 106-110 and 123, 132, 138-145 (use as src2 / store dest), 157-161, 174-179, 198, 239-243 never ran. Condition 4 and
the tail of 3 and 5 are only reasoned: a valid C program reaches them only through unspecified evaluation order, which the judge
rejects ("o0"). Weak card.
One new bug met while attacking: a 64-bit written parameter is overwritten by the entry copy (regalloc, not this function):
wide-param-home-overlaps-live-param.md.
