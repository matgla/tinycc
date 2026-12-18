# source/opt/flat/scalar/cmp_field_fuse.c

## `tcc_ir_opt_cmp_field_fuse`

- hash: c09e2fb37c
- status: draft
- report: cmp-field-fuse-deletes-live-assignment-between-compares.md, cmp-field-fuse-ignores-shift-when-masks-match.md, cmp-field-fuse-xor-self-operand-slot.md
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: rewrites

**Says.**  Rewrites a run of two or more `CMP field(A), field(B); JUMPIF != L` into `XOR A,B; [AND union]; CMP #0; JUMPIF != L`; returns the number of runs.

**Needs.**
1. Each unit branches on `!=` to the same target.
2. Both sides of a unit take the same bits and move them by the same shift.
3. All units use the same two base words.
4. The definition `cmpf_trace` reads is the only one reaching the CMP.
5. The base is unchanged from the extract (and from each unit) to the XOR position.
6. Every instruction removed between units has no other effect or reader.
7. The slots overwritten by XOR/AND have room for three operands.
8. No jump enters the removed span.
9. No later instruction reads the flags of a rewritten or removed CMP.
10. The base words are 32 bits or narrower, extended the same way on every use.
11. The base operands are valid (defined) at the XOR position.

**Checked by.**
1. Lines 143-147, 182-187.
2. Line 154/192 compare masks only; the shift is NOTHING (report 1).
3. Line 194 (`cmpf_same_base`); it ignores `is_unsigned`.
4. NOTHING (`tcc_ir_find_defining_instruction` returns the nearest textual def).
5. NOTHING.
6. NOTHING: line 172 tests only the opcode (report 2).
7. NOTHING (report 3).
8. Lines 170, 178, 182; the first JUMPIF (i+1) is not tested.
9. NOTHING.
10. NOTHING (the XOR is always INT32).
11. NOTHING beyond line 209.

**Tried.**
- 4: join.c, join2.c (ternary arm as the masked side): not fused, same.
- 5: redef.c (`x += z` after the extract): operands were VARs, not fused, same.
- 9: flags.c (third compare `<` after two units): missed.
- 10: wide.c (64-bit compares): missed.
- 11: cse.c (reused shift expressions): fused, same.
- volat.c (volatile store between units): STORE ends the run, same.

**Open.**  Conditions 4, 5, 9, 10 and 11 were barely attacked. Computed goto and asm goto entries into the span were not tried. The pass only runs when `sl_forward` reports a change; the programs used by-value struct parameters for that.

## `cmpf_is_extract_op`

- hash: da48e40bf3
- status: draft
- report: cmp-field-fuse-deletes-live-assignment-between-compares.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if the IR op is AND, SHL, SHR, NOP or ASSIGN, else 0. The caller uses it to skip over (and later NOP) instructions between two fused compare units.

**Needs.**
1. Every op it accepts is side-effect free (no store, call, flag write or memory access).
2. The accepted op's destination is only used by the compares being fused, so it may be deleted (the comment says "safe to NOP").
3. An accepted op does not redefine a base value that the fused compares read later in the span.
4. The set covers the ops the matcher needs (AND, SHL, SHR feeders), so that rejection is only a missed optimisation, never a wrong result.

**Checked by.**
1. Pure ops: the op list itself (cmp_field_fuse.c:128-129). It tests the opcode only, so any operand shape passes, including volatile or indirect operands if the IR allows them.
2. NOTHING in this function. The opcode alone cannot tell whether the result is live. The caller (cmp_field_fuse.c:172) tests only is_jump_target (line 170) and then this predicate. This is the open report cmp-field-fuse-deletes-live-assignment-between-compares.md. ASSIGN is the worst member, since it is a plain copy that often is live.
3. NOTHING (same report: a base redefined in the span).
4. Rejection only breaks the loop (line 172-173), so it is conservative.

**Tried.**  Needs 1 and 4: out/v1.c (added by the verifier): bitfield compares a/b/c and b/d joined by || on a struct by value and through pointers, and masked/shifted unsigned fields: "same", 3 of 3 lines of the function ran. Needs 2 and 3: not run. The open report already covers ASSIGN (and AND/SHL/SHR) between compares being deleted, and the task says not to reproduce open reports.

**Open.**  Not checked: whether AND/SHL/SHR with a memory-typed or volatile operand can reach this predicate, or whether the NOP'd instructions are re-checked for liveness in the rewrite part of tcc_ir_opt_cmp_field_fuse (lines after 178). Weak: one judged program (v1.c), common path only.

## `cmpf_trace`

- hash: 3b1e1accc6
- status: draft
- report: cmp-field-fuse-ignores-shift-when-masks-match.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Follows one CMP operand back through at most one AND #m / SHR #s / (SHL #a; SHR #s) chain and returns its base operand plus the bit mask of base bits the operand depends on (whole word if unrecognised).

**Needs.**
1. The mask is exactly the set of base bits the operand's value is a function of (AND: m; SHR s: ~0<<s; SHL a/SHR s, a<=s: ((1<<(32-s))-1)<<(s-a)).
2. Two operands with equal masks differ only in those bits and are aligned the same (same shift), so XOR&mask == 0 iff the operands are equal.
3. The defining instruction found is the one that reaches the CMP (single def, or the last def on every path).
4. The base operand still holds the same value at the CMP as at the extract (not redefined in between; memory lval not stored to / volatile read count unchanged).
5. Only 32-bit values are traced (dest btype INT32; base width does not truncate in the caller's INT32 XOR).
6. Immediate src2 is a plain integer (not a symbol) and shift counts are in range 0..31.
7. SHR here is a logical shift (an arithmetic shift would sign-fill bits outside the mask).

**Checked by.**
1. cmp_field_fuse.c:82, 108, 110, 118 (formulas verified by hand; width 32-s, s-a offset correct)
2. NOTHING (open report cmp-field-fuse-ignores-shift-when-masks-match.md: no shift is recorded, only the mask)
3. cmp_field_fuse.c:71-73 via vreg_def_use.c: tcc_ir_find_defining_instruction (single-def fast path 170; otherwise a linear backward walk 173-179, no CFG)
4. NOTHING in cmpf_trace (caller cmp_field_fuse only restricts instructions between units, line 126-130; ASSIGN is allowed; open report cmp-field-fuse-deletes-live-assignment-between-compares.md)
5. cmp_field_fuse.c:75, 102 (dest btype INT32); lval/64-bit whole-word base at 66-67 has NOTHING beyond caller's cmpf_same_base btype equality (cmp_field_fuse.c:41)
6. cmp_field_fuse.c:79, 85, 88, 101, 105 (is_sym tests, 0..31, a>=0)
7. cmp_field_fuse.c:85 (only TCCIR_OP_SHR matched; SAR is another op)

**Tried.**
- 2: out/b1.c, b2.c, d2.c (bitfield compares: low, mid, top fields, repeated field); all "same"; the known shift report covers the failing shape, not re-derived.
- 3: out/c1.c g (t assigned on two if/else arms, then compared next to another field compare): "same"; the ternary/if-else arms did not leave an AND as the last linear def, so the shape was not reached.
- 4: out/b3.c f/h (struct reassigned/modified between extract and compare), out/b2.c h: "same" (shape did not reach the fuse or was guarded by something outside this function).
- 5: out/b4.c f (64-bit whole-word compare twice), g (word compare mixed with field), h (volatile): "same"; out/d1.c (SHR on lval, narrow-typed SHR dest, OR): "same".
- 6/7: out/c1.c k, d1.c f/g/h.

**Open.**  Weak: the pass only fires after sl_forward finds work in the function (memory_trigger), so programs must compare bitfields of struct copies or locals; plain-int programs (out/a1-a3) were "missed". Never run: line 73 (no def found), 89 (s>31); 76 (non-INT32 dest) ran only in c1.c and d1.c, 121 only in some files; the lval SHR (91) falling to 117 ran. Whether a multi-def (non-SSA) vreg, a volatile lval base, or a 64-bit lval base can reach the fuse with a wrong result is not decided: no program reached those shapes. No new bug found.

## `cmpf_same_base`

- hash: 72d5dbf400
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if operands `a` and `b` denote the same base word (`TEMP`/`PARAM` vreg, `SYMREF` symbol+addend, or equal `imm32`, with equal `is_lval` and `btype`), and 0 otherwise.

**Needs.**
1. `a` and `b` have the same indirection (`is_lval`) and access width (`btype`).
2. If either has a vreg (`va >= 0 || vb >= 0`), both name the same vreg (`va == vb`), and that vreg is not redefined between the two compares.
3. If `a` and `b` are memory lvalues (`is_lval`), they are not `volatile` (fusing drops separate reads) and no store/call modifies the memory between the two compares; for `IROP_TAG_STACKOFF`, `is_param` also matches; for narrow `is_lval` (`INT8`/`INT16`), `is_unsigned` matches; for `SYMREF`, symbols are not aliases of different symbols.

**Checked by.**
1. `cmpf_same_base:39-42` checks `a.is_lval != b.is_lval` and `irop_get_btype(a) != irop_get_btype(b)`.
2. `cmpf_same_base:43-45` checks `va >= 0 && va == vb`; `cmp_field_fuse.c:168-174` stops if anything other than `AND/SHL/SHR/NOP/ASSIGN` sits between units, though `ASSIGN` could redefine a `VAR`/`TEMP` (open report `cmp-field-fuse-deletes-live-assignment-between-compares.md` notes caller span removal).
3. NOTHING for `is_volatile`, `is_param` on `STACKOFF`, or `is_unsigned` on narrow lvalues (caller `cmpf_trace` skips `is_lval` only when directly in `CMP`, whereas `AND(g_va, mask)` puts `GlobalSym(g_va)***DEREF***` into `baseA`).

**Tried.**
- `out/t17_cmpf.c` (`same`, 6/15 lines: `TEMP`/`PARAM` path) and `out/t29_cmpf_sym.c` (`same`, 10/15 lines: `SYMREF` path `48-53` including `volatile unsigned g_va, g_vb`, where `cmp_field_fuse` fused `g_va`/`g_vb` reads into `XOR` without runtime divergence).

**Open.**
- Lines 40-42 (`is_lval !=` / `btype !=`), 46-47 (`tag !=`), and 54 (`imm32 ==`) were not hit; whether fusing `volatile` globals in `cmp_field_fuse` drops a required volatile read at `-O1+` is latent (no runtime value mismatch without external volatile mutation).
