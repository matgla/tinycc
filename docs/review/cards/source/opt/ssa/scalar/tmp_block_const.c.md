# source/opt/ssa/scalar/tmp_block_const.c

## `ssa_opt_tmp_block_const`

- hash: 3f997fa3cb
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Returns the number of rewrites: one linear walk in which, inside each segment that no jump enters, a TEMP's reaching 32-bit constant is substituted into later plain INT32 reads of it, and a pure 32-bit binary whose two operands both resolve to constants becomes `ASSIGN #c`.

**Needs.**

1. Every instruction control can enter from anywhere but the previous instruction's fallthrough must start a new segment, so facts are killed there: JUMP/JUMPIF targets, switch-table targets, computed-goto targets, `asm goto` labels, the landing after setjmp.
2. Between a fact and its use nothing but a def may change the temp's value: a non-lval TEMP dest of any op (the ASSIGN and STORE value forms included), the pointer and dest of a LOAD/STORE_POSTINC, an inline-asm output.  A store *through* the temp's value (an lval dest) must leave the fact alone.
3. A fact may be recorded only where the reaching def fully defines the temp's 32-bit value.
4. A substituted immediate must be legal in the slot it replaces, and must carry the read's signedness.
5. A folded op must be pure, must not leave a later op reading flags it no longer sets, and its two operands must be the values the op would have computed from, src2's barrel-shift annotation included.
6. Each replaced operand must have exactly one SSA_USE_INSTR entry for that instruction removed from its vinfo.
7. Every TEMP position and every jump target must be inside the arrays it indexes.

**Checked by.**

1. 122-127 (JUMP/JUMPIF), 129-137 (switch tables), 117-121 (IJUMP returns 0).  The three kinds this pass does not enumerate are excluded before it can run: `ir/ssa.c: ssa_has_unsupported_ops` (156-165) refuses SSA construction for `func_has_asm_goto`, IJUMP, SETJMP and NL_SETJMP, nothing is promoted, and `ir/regalloc_entry.c:3000-3004` then takes `ssa_fallback_passes`, which has no tmp_block_const.
2. 261-282 (any op with a non-lval TEMP dest drops the fact; the lval dest is skipped at 264), 155-174 (POSTINC drops dest, src1 and src2).
3. 270-279 (ASSIGN or STORE, INT32 dest, plain integer immediate source).
4. 223 (not SWITCH_TABLE, not LEA), 233-234 (no barrel shift on src2), 237-242 (TEMP, plain vreg, not lval, not llocal, INT32), 247-255 (the new operand keeps `is_unsigned`).  That the backend accepts an immediate in *every* src1/src2 slot: NOTHING.
5. 43-55 (`tbc_foldable_binop` holds no flag-setting op: `ir/op_props.c` gives IR_HZ_FLAGS_SET only to CMP, TEST_ZERO, FCMP, ADC_GEN, SUBC_GEN), 179-184 (INT32 dest, non-lval TEMP), 191-196 (annotation, then the shared evaluator), 196.  That folding an annotated op leaves no stale annotation behind: NOTHING.
6. 198-210 (fold), 249-251 (substitution).
7. 125, 133, 135 (targets), 169-171 (POSTINC), 244 through `tbc_lookup` 67, 267.

**Tried.**

1. Nothing to try against the enumerated jumps: z1.c (a diamond before the fact) and q2.c (a 16-way switch, which does become a jump table) ran 124-126, 131-136 and 148 and were judged "same"; ag1.c carries an `asm goto` and shows the pass is never scheduled for that body (0 occurrences in the dump).
2. z3.c (the address of the local escapes to a callee that writes it): the local stays a VAR, no fact is recorded and no substitution runs - "same", 60 of 116 lines.  m1.c..m4.c (the address does not escape) likewise keep the local in memory.
3. No attack: 270-279 only fires on a full 32-bit def, and an imm source is the whole condition.
4. The known constant was put into src2 of a SUB and of a UDIV (q1.c, 255 ran), into src2 of a UDIV, UMOD and a signed DIV with the divisor 3022226232 (y1.c, y2.c, y5.c), and into a shift count (q4.c): all "same".
5. The fold itself was driven through ADD, XOR, MUL, SUB, UDIV, UMOD, signed DIV and SHR on constants, including a negative divisor and a value above INT32_MAX (x5.c, y1.c, y2.c, y5.c, y6.c, z1.c): all "same".
6. Read only: a double removal needs src1 and src2 to be the same temp, which no program here produced.
7. No program overflowed a position or a target.

**Open.**

- 155-174 never ran: q3.c's `*q++` loop produced no LOAD/STORE_POSTINC anywhere in its dump, so the POSTINC drop of facts is read, not attacked.
- 188-195 and 233-234 never ran (every verdict lists 234 as not run).  `ir->barrel_shifts` is filled by `tcc_ir_barrel_shift_fusion` after regalloc and by `ssa:addr_reassoc`, which runs after the main loop, so only the tail run of this pass can see an annotation.  Whether folding an annotated op leaves an annotation on the new ASSIGN was not reviewed.
- 119-120 is unreachable: `ssa_has_unsupported_ops` already refuses a body with an IJUMP.
- Not looked at: the ARM backend's handling of an immediate in operand slots other than the ones named under Tried, and whether any op ever puts a TEMP vreg in a slot that carries a parameter word (src2 of UBFX/SBFX/CALLARG/FUNCPARAM, src1 of INLINE_ASM/SET_CHAIN) - the tag test at 239 should exclude it, but no program exercised it.
- The multi-def shape this pass exists for needs a local with two or more defs whose reaching def is a constant; every program here was built from `tests/ir_tests/414_fuzz_cprop_assign_store_redef.c`, and one hit in ten is normal, so a shape that defeats one of the checks above may still exist.

## `tbc_apply_barrel`

- hash: 52985cdcf7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies the recorded barrel shift/rotate (kind<<5|amount) to a 32-bit value and returns the result.

**Needs.**
1. Encoding matches the producer: 1=SHL 2=SHR 3=SAR 4=ROR, 5-bit amount.
2. Amount 0 right shift/ROR never recorded (would be RRX/shift-by-32); ROR by 0 would still be safe via &31.
3. No C undefined shift: amt in 0..31.

**Checked by.**
1. barrel_shift.c:237 writes (stype<<5)|amount, stype 1..4 as documented.
2. barrel_shift.c:171-181 rejects amount outside 0..31 and amount 0 for non-SHL; here `(32-amt)&31` and amt<=31 keep shifts defined.
3. line 30 masks to 5 bits, so every shift is < 32.

**Tried.**  Programs a.c, b.c (constant temps used as shifted src2 with ADD/XOR/AND/OR/SUB/MUL): judged same, but tbc_apply_barrel itself never ran (earlier passes fold the constants first or the fusion does not fire), so no test reached it. Added in verification (2026-12-09): c.c (constants chosen on a branch only the SSA phase folds, then used as a shifted src2) ran 7 of 10 lines (SHL and SHR ran; SAR, ROR and default, lines 35-37, did not): same at all levels.

**Open.**  The SAR/ROR cases (lines 35-37) not reached; correct by reading.

## `tbc_foldable_binop`

- hash: a499e32420
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for pure 32-bit binary ops whose fold is allowed, 0 otherwise (ADC/SUBC, 64-bit helpers excluded).

**Needs.**
1. Every listed op is a pure function of (src1, src2) with ARM semantics.
2. Ops with side effects (flags, carry coupling) absent.
3. DIV/IMOD by zero or INT_MIN/-1 not folded wrongly.

**Checked by.**
1. List is pure ALU ops; ADC/SUBC/CMP etc. excluded (line 42 comment).
2. Same list.
3. Delegated to sccp_eval_binary -> ir_opt_const_binop returns 0 for undefined cases (sccp.c:1301); not re-read in depth.

**Tried.**  a.c f1/f3 fold DIV, UDIV, IMOD, UMOD, SHL, SHR, SAR, ROR, MUL on constant temps with negative/high-bit values: same at all levels.

**Open.**  ir_opt_const_binop division by 0 / INT_MIN/-1 not examined.

## `tbc_lookup`

- hash: 54daa811bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the stored constant for temp position pos if its fact belongs to the current generation.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

## `tbc_imm32_of`

- hash: bf20c534a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the low 32 bits of a plain IMM32 or I64-pool immediate.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

## `tbc_resolve`

- hash: 230bec002b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resolves an operand to a known 32-bit value: plain int immediate, or a non-lval INT32 temp with a live fact.

**Needs.**
1. Operand is non-lval, non-sym (immediate path via irop_is_plain_imm).
2. Temp operand is a plain INT32 vreg, not lval/llocal.
3. Fact is from the current block generation.

**Checked by.**
1. tbc_imm32_of line 78 (irop_is_plain_imm).
2. lines 90-94.
3. tbc_lookup line 67 (gen == cur_gen); gen cleared on redefinition (line 267) and postinc (line ~150).

**Tried.**  b.c/a.c: constants through temps, with a branch (g2): same.

**Open.**  Signedness of the fact (is_unsigned) is not used here; callers use 32-bit values only. VAR operand uses are not resolved (returns 0), safe.
