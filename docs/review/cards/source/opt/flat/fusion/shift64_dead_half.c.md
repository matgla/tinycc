# source/opt/flat/fusion/shift64_dead_half.c

## `s64_first_uses`

- hash: 5efdeab83f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Fills first[2*p], first[2*p+1] with the indices of the first two non-NOP instructions that read TEMP p as src1 or src2 (-1 if fewer), counting an instruction once if both sources are the same vreg.

**Needs.**
1. first[] is entirely initialised to -1 for 2*nt entries, and the caller allocated at least that (2*(nt+1)).
2. NOP instructions are skipped.
3. Every read of a TEMP by a non-NOP instruction through src1/src2 is recorded, in program order.
4. An instruction naming the same TEMP in both sources is counted once (so the second slot is a different instruction).
5. A TEMP position >= nt is not written out of bounds.
6. Reads of the TEMP through the dest operand (STORE address, accumulator) are not seen: the caller must exclude them.
7. When instruction i itself reads dv, first[2dp]==i and the other slot is the use; this equals the old scan (j != i).

**Checked by.**
1. lines 93-94 (loop to 2*nt); shift64_dead_half.c: s64_mark_dead_hi allocates 2*(nt+1)
2. line 98
3. lines 100-112 (src1/src2 only, vreg type TEMP)
4. line 103 (a==1 && v[1]==v[0])
5. lines 106-107
6. NOTHING here; shift64_dead_half.c: s64_mark_dead_hi via tcc_ir_vreg_has_single_use (comment claims the MLA blind spot is rejected; not verified)
7. NOTHING in this function (the caller picks the other slot, line 157)

**Tried.**
6. a1.c, a2.c, b1.c: 64-bit shifts >=32 consumed as a store index, a struct store, a product, a conditional-expression temp (multi-def), loops. All "same", no miscompile.
7. Lines 110-111 never ran in any program, so the second slot (needs 4 and 7) is untested.

**Open.**  Weak: the function ran, but lines 107 and 110-111 never did (16 of 19 lines). Whether a single-use TEMP whose only other read is through a dest operand is excluded by tcc_ir_vreg_has_single_use is not checked. The caller's non-first_uses branch (dp >= nt) was not exercised.

## `tcc_ir_opt_shift64_dead_half`

- hash: 441f84656d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Annotates (never rewrites) 64-bit SHR/SAR-by->=32 consumers: bit0 (value 1) skip_lo on a single-use 64-bit SHL feeding such a shift, bit1 (value 2) skip_hi on a register-dest SHR/SAR by >=32 whose single use reads only the low word.

**Needs.**
1. The SHL found via def_idx[] (last def of the TEMP) is the only def of s1 and is the one the SHR reads (TEMP single-def; no def after the SHR in a loop).
2. The SHL's low result word is read by nobody: T1 has exactly one use (the SHR), not coalesced, not read via a spill/reload or class member.
3. The SHR/SAR shift count is a constant >= 32 (and < 64), so only T1.hi is read.
4. For skip_hi: dest is a plain register TEMP (not lval), single use, not coalesced.
5. The single use found (first[] / linear scan) is the actual use; uses via dest-as-pointer or other slots are not missed.
6. s64_use_reads_low_only: a non-pair-typed operand really makes codegen read only the low register, for every op kind (ASSIGN narrowing, CMP, calls, stores, shifts, MUL).
7. Annotation is keyed by orig_index and is valid for the FINAL IR; table is recomputed from zero, sized max_orig_index+1.
8. def->orig_index / q->orig_index is in range of the table for the skip_lo path.

**Checked by.**
1. NOTHING (comment line 196 claims single-def "in practice"; line 229 keeps the last def only)
2. 270 (tcc_ir_vreg_has_single_use + tcc_ir_vreg_coalesced)
3. 252 (>=32 only; no upper bound, but C makes >=64 UB)
4. 129, 135, 138, 146
5. 146-168 (single use gate; first[] holds first two users, only src slots)
6. 61-68 (s64_use_reads_low_only; relies on machine_op.c is_64bit, not read)
7. 244 memset + regalloc.c:1451 call position
8. skip_hi: 140-141; skip_lo: NOTHING (line 277 indexes def->orig_index without the range test and the table is allocated at 274 with max_orig_index+1)

**Tried.**
1. Loops with SHL temp defined per iteration (a3.c m1), SHL in branches (m3): same.
2. Single-use shift extract, multi-use T1 (t>>33 plus t, a3 m2; a1 f7): same.
3. Count 32, 33..63 with variable and constant SHL count, SHL >=32 (a4 n1, n2): same.
4. skip_hi consumers: int/ASSIGN narrowing, sign-extension to i64, store to global/volatile/short ptr, convert to double/float, mul, switch, compare, array index, bitfield read/write (a1, a2, a3, a4): same.
5. Not tried: dest-lval SHL, a def after the use via back edge; orig_index range on skip_lo.

**Open.**  Weak: ran 56-59 of 68 lines but only ~12 programs' worth of shapes, all "same"; lines 187, 191-193, 213, 244, 255, 261, 269 never ran (270-271 ran in a3.c only). Not read: machine_op.c / thumb_emit_shift64_mop (the real consumer of the bits), has_single_use body.

## `s64_use_reads_low_only`

- hash: 3a32e8b35f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff instruction `u` references `vreg` in `src1`/`src2` and either `u` is a narrowing `ASSIGN` (`!dest_needs_pair`) or every slot of `u` naming `vreg` has `!irop_needs_pair`.

**Needs.**
1. `u` names `vreg` in `src1` or `src2`.
2. If `u` is `TCCIR_OP_ASSIGN` with `m1 && !m2` and `!tcc_ir_op_dest_needs_pair(ir, u)`, codegen (`tcc_gen_machine_assign_mop_ex`) reads only the low half of `src1`.
3. Otherwise every slot (`s1`, `s2`) naming `vreg` has `!irop_needs_pair` so codegen (`machine_op.c:108`) sets `is_64bit = false` and never reads the high register/spill half.

**Checked by.**
1. `shift64_dead_half.c:48-53`.
2. `shift64_dead_half.c:61-63`; verified against `arm-thumb-alu.c:3415-3422` (`src.is_64bit && !dest.is_64bit` calls `mach_make_lo_half(&src)`).
3. `shift64_dead_half.c:65-69`; verified against `machine_op.c:108` (`m.is_64bit = (bool)irop_needs_pair(*op)`).

**Tried.**  `out/and64_narrow_attacks.c`, `out/and64_narrow_edges.c`, `out/s64_and_sib_extra.c`, `out/cn64_direct_temp.c`, `out/pack64_u64x_cov.c` (`same`, 11/15 lines ran covering both `ASSIGN` truncation and non-pair `AND`/`ADD`/`STORE` uses).

**Open.**  none

## `s64_mark_dead_hi`

- hash: e296e5dc59
- status: draft
- report: orig-index-still-shared-at-codegen.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets bit 1 (`skip_hi`) of `ir->shift64_dead_half[q->orig_index]` on 64-bit `SHR`/`SAR` by `>= 32` into a non-lval, non-coalesced single-use `TEMP` whose sole consumer passes `s64_use_reads_low_only`.

**Needs.**
1. `q->op` is `TCCIR_OP_SHR` or `TCCIR_OP_SAR`, `src2` is immediate `>= 32`, `dest` is pair-typed, `!dest.is_lval`, and `dv` is a `TEMP` vreg.
2. `dv` has a single use (`j != i`) and is not coalesced (`!tcc_ir_vreg_coalesced(ir, dv)`), and no untracked slot (such as `STORE` dest, `INLINE_ASM` input) reads `dv`'s high word.
3. The unique consumer `j` passes `s64_use_reads_low_only`, and codegen's `skip_hi` paths (`sh >= 32`) never read `dst_hi` or rely on `dst_hi` being written.
4. `q->orig_index` is in `[0, max_orig_index]` and not shared with another shift whose high half is live.

**Checked by.**
1. `shift64_dead_half.c:124-139`.
2. `shift64_dead_half.c:146-167` (`tcc_ir_vreg_has_single_use` rejects `MLA` accum, `tcc_ir_vreg_coalesced` rejects coalesced intervals, `s64_first_uses` locates `j`). `STORE` dest only reads a 32-bit pointer; inline asm inputs are passed via `VAR`s.
3. `shift64_dead_half.c:167`; verified against `arm-thumb-alu.c:1280-1340` (`sh == 32`, `sh < 64` including `dst_lo == src_hi` aliasing at lines 1317-1325).
4. `shift64_dead_half.c:140-141`; **NOTHING** guards shared `orig_index` (open report `orig-index-still-shared-at-codegen.md`).

**Tried.**  `out/and64_narrow_attacks.c`, `out/and64_narrow_edges.c`, `out/s64_and_sib_extra.c`, `out/cn64_direct_temp.c` (`same`, up to 32/42 lines ran, covering both `SHR` and `SAR` at shifts 32, 40, 45).

**Open.**  none
