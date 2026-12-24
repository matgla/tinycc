# source/opt/flat/fusion/and64_narrow.c

## `tcc_ir_opt_and64_narrow`

- hash: ec774cb609
- status: draft
- report: and64-narrow-shrinks-volatile-64bit-load.md, vrp-and-test-narrowed-64bit-operand-gets-32bit-range.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Rewrites a 64-bit `TCCIR_OP_AND` whose `src2` immediate has a zero high 32-bit word and whose non-lval `TEMP` `dest` has a single low-word-only consumer into a 32-bit `IROP_BTYPE_INT32` `AND`.

**Needs.**
1. `q->op == TCCIR_OP_AND`, `dest` is a pair-typed non-lval `TEMP` vreg (`!dest.is_lval`, `TCCIR_VREG_TYPE_TEMP`).
2. `src2` is an immediate (non-lval, non-sym) whose high 32 bits are zero (`(imm >> 32) == 0`).
3. `src1` is a pair-typed operand (`irop_needs_pair(src1)`) whose low 32 bits can be read at `IROP_BTYPE_INT32` without dropping a 64-bit `volatile` access or breaking downstream passes (`ssa:vrp`).
4. `dv` has only one use in the function (at `j != i`, excluding `i`), and that sole consumer `u` reads only the low 32 bits of `dv`.
5. No other instruction reads `dv` in an untracked slot (e.g. `STORE` dest or `MLA` accum), and any redefinition of `dv` is likewise only read low-only at `u`.

**Checked by.**
1. `and64_narrow.c:76,80,84-88`.
2. `and64_narrow.c:92,96-98` (`irop_is_immediate`, `(imm >> 32) != 0`).
3. `and64_narrow.c:100` checks `irop_needs_pair(src1)`. **NOTHING** checks `tcc_ir_access_is_volatile(ir, src1)` when `src1.is_lval` (open report `and64-narrow-shrinks-volatile-64bit-load.md`), and **NOTHING** prevents downstream `ssa:vrp` from mistaking the narrowed `src1` operand for a full 64-bit range (open report `vrp-and-test-narrowed-64bit-operand-gets-32bit-range.md`).
4. `and64_narrow.c:103` (`tcc_ir_vreg_has_single_use(ir, dv, i)`), `and64_narrow.c:106-120` (`a64_use_reads_low_only(ir, u, dv)`).
5. `vreg_def_use.c:209,232` rejects `MLA` accum; **NOTHING** counts `STORE`/`STORE_INDEXED`/`STORE_POSTINC` `dest` in `tcc_ir_vreg_has_single_use` (safe when `dest` is a 32-bit pointer, reading only low word).

**Tried.**  `out/and64_narrow_attacks.c`, `out/and64_narrow_edges.c`, `out/cn64_direct_temp.c`, `out/pack64_u64x_cov.c` (`same`, up to 44/52 lines covered): tested `TEMP`, `*p` (`is_lval`), global `SYMREF`, `SELECT`, `CMP`, `RETURNVALUE`, `FUNCPARAMVAL`, `STORE`, multi-def ternary, and `0x80000000ULL` non-VRP cases. Did not duplicate the two open reports.

**Open.**  nothing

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
