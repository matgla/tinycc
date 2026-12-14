# source/opt/flat/fusion/and64_narrow.c

## `tcc_ir_opt_and64_narrow`

- hash: ec774cb609
- status: draft
- report: and64-narrow-wrong-value-in-64bit-mix.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Retypes a 64-bit `TEMP = src1 AND #imm` (imm high word 0) to a 32-bit AND, with 32-bit dest, src1 and mask, when
the temp's one use reads only its low word; returns the number rewritten.

**Needs.**
1. The mask's high word is zero.
2. The dest is a pair-typed temp held in a register, not memory.
3. The dest has exactly one use, counting every operand slot that can read it.
4. That use reads only the low word.
5. The dest vreg has one definition, or every other definition stays right when this one becomes 32-bit.
6. Reading only the low word of src1 gives the same value (little-endian, also when src1 is an lvalue).
7. If src1 is a memory access, changing its width is not observable (not volatile).
8. src2 is a real constant whose value is what `irop_get_imm64_ex` returns (not an address or an lvalue).
9. The 32-bit mask operand keeps the low 32 bits of the mask.
10. Retyping src1 does not change the width regalloc and codegen give src1's own vreg.

**Checked by.**
1. and64_narrow.c:97
2. and64_narrow.c:80, 84, 87
3. and64_narrow.c:103 (src1, src2, MAC accumulator; a dest slot used as a store address is not counted, but reads only 32 bits)
4. and64_narrow.c:55-62
5. NOTHING (open report)
6. and64_narrow.c:100 (pair-typed); little-endian is the target's
7. NOTHING
8. and64_narrow.c:92 (`irop_is_immediate` refuses lvalues and symbol refs)
9. and64_narrow.c:132
10. NOTHING in this function

**Tried.**
- 5: only incidentally, ternaries `c ? (a & m) : b` and the reverse, truncated and not (b.c): same. The open report covers it.
- 7: v.c (`unsigned t = g & 0xff;`, `extern volatile uint64_t g`), -O1 disassembly: with the pass one `ldr` (4 bytes);
  with `TCC_DISABLE_PASS=and64_narrow` an `ldrd`. The condition is false: a volatile 64-bit read becomes a 32-bit read.
  The judge cannot see access width, so it is not judged and no report was written.
- 10: 64-bit parameters used only in the AND with parameters after them (a.c p1, p2): same.
- 10: six 64-bit values live in a loop (b.c s): same.
- 3, 4: narrow, signed, double and widening-multiply consumers, switch, shift count, compare (a.c, b.c, c.c): same.
- 6: global, array, post-increment and packed-member operands, store between reads (c.c, d.c): same.

**Open.**
- Condition 7 is violated (see Tried). It matters for 64-bit memory-mapped registers; whether to file it is for the owner,
  since no judged program can show it. Likely fix: skip when src1 is a volatile lvalue.
- Only four judged programs (a.c to d.c), plus v.c by hand; the bail-out lines 81, 85, 93, 98, 101, 104 never ran
  under the judge. "same" proves none of the conditions.
- The open report's failing AND is still not identified; h2.c was not rerun or reduced.

## `a64_use_reads_low_only`

- hash: 1d7c1bc35e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when the single use `u` of pair-typed temp `vreg` reads only its low word (a non-pair operand naming it, or a narrowing ASSIGN), else 0.

**Needs.**
1. `u` really names `vreg` in src1 or src2; otherwise 0 (line 52).
2. A use of `vreg` in the dest slot (STORE/CALL address read etc.) is not missed as "no use".
3. For ASSIGN with src1 == vreg and non-pair dest, the value read is the low word only.
4. For other ops, an operand of the vreg with a non-pair btype makes codegen read only the low register, even if the op's dest is pair-typed (64-bit ADD/SHL/MUL with narrowed src).
5. When both operands match, both are checked (not only the first).
6. A non-pair btype that is still a float/64-bit-in-regs type (double on soft float) is not mistaken for "low only".

**Checked by.**
1. and64_narrow.c:52
2. NOTHING here; the caller's scan (and64_narrow.c:114) looks only at src slots, so a dest-slot use finds no user and low_only stays 0 (conservative).
3. and64_narrow.c:55
4. NOTHING (rests on codegen deriving is_64bit from the operand btype, a claim in the comment at 41-45)
5. and64_narrow.c:58-61
6. NOTHING (irop_needs_pair, not read)

**Tried.**
- 4: out/a1.c, b1.c, c1.c: 64-bit add/sub/shl/or/mul/cmp/shift-by-mask with the masked temp as src1 and src2, narrowing casts, call args, stores. All "same"; the pass fired.
- 6: out/a2.c, b2.c (double/float conversion, masks 0xffffffff and 0xf0f0f0f0): "missed", the pass did not run, so nothing is shown.

**Open.**  Lines 53 and 62 never ran in any program (the no-match return and the plain non-pair return 1 for non-ASSIGN ops); 60-61 (the m2 checks) ran only in b1.c (verifier re-judge); the hit rate is low. Dest-slot uses, float conversion of the masked value and the codegen claim in the comment were not verified. Known open reports on the file (volatile 64-bit load, wrong value in 64-bit mix) are not about this function. The judge needed three tries to build; shared-build races.
