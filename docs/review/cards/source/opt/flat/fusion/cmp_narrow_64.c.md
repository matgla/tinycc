# source/opt/flat/fusion/cmp_narrow_64.c

## `tcc_ir_opt_cmp_narrow_64`

- hash: dd98af46bc
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites a 64-bit CMP whose both operands have a provably zero high word into a 32-bit CMP (re-encoding constants, exchanging constant-in-src1 back and mirroring the flag readers), when the consumer condition is EQ/NE/unsigned order.

**Needs.**
1. The consumer condition is width-invariant (EQ, NE, ULT, ULE, UGT, UGE); signed order is excluded.
2. Every flag reader of the CMP has such a condition, not only the first.
3. A TEMP operand's hi word is zero at the compare: the def found is the one reaching it (def_idx keeps the last def in linear order, and may be after the CMP or one of several).
4. The def kind really zeroes the hi word (ZEXT; logical SHR of a 64-bit value by >=32; AND with a mask with hi=0); SAR is not taken for SHR.
5. The operand is the vreg itself, not a deref/stack slot/symbol read.
6. A VAR operand has a single def, its address never escapes (LEA), and the def seen is the one reaching the compare.
7. The STORE-defined VAR constant path (z2==2): sole defining STORE before the CMP, no other writer of the VAR, no escaped address.
8. Swap: all flag readers contiguous, none behind a jump target, all conditions mirrorable; no flag reader elsewhere (e.g. a JUMPIF at a jump target of the first reader).
9. Constants re-encoded in 32 bits keep signedness: hi==0 and the condition is unsigned, so imm32 reinterpretation is safe.

**Checked by.**
1. lines 232-233 (token list), 237.
2. NOTHING for the non-swap path (loop 221-236 breaks after the first reader); swap path checks all readers (289-309) for mirrorability only, not for class.
3. line 200 (def_idx = last def, no dominance/reach test); only pos<=max_tmp_pos is checked. NOTHING that the def precedes the CMP or is the only one.
4. lines 79-101; SAR is a separate op (tccir.h:50).
5. line 42 (cn64_hi_is_zero), and 258-260 for the VAR const path.
6. lines 61-73 (single def + LEA scan).
7. lines 167-172, 183-188, 258-262 (var_unsure on 2nd STORE def or LEA). NOTHING for non-STORE writers of the VAR (ASSIGN/ADD with dest V are not counted in var_def_idx), but see Tried.
8. lines 285-309.
9. lines 232-233 and 266-268.

**Tried.**
2. Frontend gives one CMP per condition, so a second reader with a different class was not constructible; b3.c (several uses of one pair) all same.
3. Ternary results (b1.c, c1.c, f1.c): the temp is defined twice but the last def in linear order is always a LOAD or an ASSIGN, never ZEXT/AND/SHR, so the miscompiling shape (hi-zero def last, 64-bit def earlier) did not come out; loop-carried temps not constructible. Attacked, not guarded.
7. a1.c, g1.c (VAR modified by add/mul in a loop, by &x store, through p): same; the STORE-defined VAR const path (259-270) was never reached to narrowing, because locals are V <-- #imm [ASSIGN] in this pipeline, not STORE (d1.c, e1.c); volatile/struct/array locals are StackLoc, not VAR.
4. SAR/SHR shapes (a3.c unclean, b2.c, g2.c): same; edge constants 0x7fffffff/0x80000000/0xffffffff in g2.c: same.

**Open.**  Lines 157-178 and 259-270 (STORE-defined VAR) are never reached by programs I could write, so condition 7 is neither broken nor proven; the VAR def-census 158-178 ignores non-STORE writers, which is only harmless while that path is unreachable. Condition 3 (def_idx = last def, not reaching def) is a latent hole: needs a multi-def temp whose last def is ZEXT/AND/SHR. Weak: no hit; most of the narrowing branch ran only via simple shapes.

## `cn64_hi_is_zero`

- hash: 7231f223b4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 2 (and `*imm_out`) if `op` is a 32-bit-range immediate, 1 if `op` is a non-lval `TEMP` or single-def non-escaped `VAR` defined by `ZEXT`, `SHR >= 32` of an `INT64`, or `AND` with a `>= 0`/high-zero mask, else 0.

**Needs.**
1. If `op` is immediate, `(uint64_t)irop_get_imm64_ex(ir, op) >> 32 == 0` (note `IMM32` negative values sign-extend so `>> 32 != 0`).
2. Otherwise `op` must directly read the vreg's value (`irop_dest_defines_vreg(op)`, not a deref/symref/llocal), and `vr >= 0`.
3. If `vr` is a `TEMP`: `def_idx[pos]` must be the ONLY definition of `vr` and must precede the `CMP` (not be from a later instruction or another branch).
4. If `vr` is a `VAR`: `vr` must have a single definition before the `CMP`, must not have its address taken (`LEA`) or be modified via a nested-function static chain or `volatile` storage, and narrowing `CMP` must not drop a 64-bit `volatile` access.
5. `qd` (`ZEXT`, `SHR >= 32` on `INT64`, or `AND` with zero-hi-word immediate) must guarantee bits 32..63 of `qd`'s destination are zero.

**Checked by.**
1. `cmp_narrow_64.c:26-34`.
2. `cmp_narrow_64.c:42-47`.
3. `cmp_narrow_64.c:50-55` reads `def_idx[pos]`. **NOTHING** in `cn64_hi_is_zero` or `tcc_ir_opt_cmp_narrow_64` (`cmp_narrow_64.c:195-200`) checks `tcc_ir_vreg_has_single_def` or `di < cmp_idx` for `TEMP` (unlike `VAR`, which checks both `single_def` and `var_unsure`).
4. `cmp_narrow_64.c:61-73` checks `tcc_ir_vreg_has_single_def` and `TCCIR_OP_LEA`. **NOTHING** checks `di < cmp_idx`, `tcc_ir_frame_shared_with_nested(ir)`, or `volatile`.
5. `cmp_narrow_64.c:78-102`.

**Tried.**  `out/cn64_multidef_temp.c`, `out/cn64_direct_temp.c`, `out/cn64_hit_test.c`, `out/cn64_extra_cases.c`, `out/cn64_nested_capture.c`, `out/volatile_cmp_test.c` (`same`, covering 39+32+35 lines of 48): ternary merge `TEMP`s emit `ASSIGN` at the join rather than `ZEXT`/`SHR`/`AND` directly, nested-captured `VAR`s are accessed via `LOAD`/frame slots, and `volatile` `VAR` kept `ldrd` in disassembly.

**Open.**  `TEMP` missing single-def / `di < cmp_idx` check is latent unless an earlier pass produces a multi-def `TEMP` whose last def is `ZEXT`/`SHR`/`AND`.
