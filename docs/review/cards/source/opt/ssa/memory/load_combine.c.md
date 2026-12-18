# source/opt/ssa/memory/load_combine.c

## `lc_try_root`

- hash: 24396f1f17
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites a TEMP-defined OR chain of 2, 4 or 8 zero-extended byte loads at consecutive addresses (little endian) into one wide LOAD / LOAD_INDEXED (unsigned, UNDERALIGN) in place of the root OR.

**Needs.**
1. The root is an OR into a plain TEMP (not an lvalue) of 32 or 64 bits.
2. The OR/SHL/ZEXT/ASSIGN tree consists of exactly n distinct byte leaves, each a zero-extended byte, at distinct byte shifts 0..n-1, no bits lost to truncation, nothing else ORed in.
3. The leaves read consecutive addresses off one base (same vreg, or one stack frame), shift k at address k.
4. None of the byte reads is volatile.
5. The base vreg has one definition (or is a never-written parameter), so it still holds the same value at the root.
6. Memory does not change, and nothing else observable happens, between the first chain instruction and the root (the wide read at the root equals the byte reads at their places).
7. Every chain instruction runs on the one path that reaches the root: no join or branch inside, root is last and the only def of its temp.
8. A 64-bit root is only rewritten for n == 8 (the partial chain keeps its zero extension).
9. A misaligned wide LDR/LDRH is legal on the target.
10. The target is little endian.
11. The new instruction is consistent: dest and source carry the access width and unsigned, UNDERALIGN is set, the OR's side-table entries (barrel shift) are not inherited.

**Checked by.**
1. 312-314.
2. 321-331; lc_collect 213 and 271 (limit and shift), 226-228 (fused shift only as OR lsl 8/16/24), 263 (SHL multiple of 8, < width), 244-245 (no sign-extending copy in 64 bit); lc_byte_leaf 130-132, 142, 154, 176 (zext), lc_low_byte_op 85.
3. 332-335 (indexed forms off = idx << scale, lc_byte_leaf 188-191).
4. lc_byte_leaf 142, 156, 184.
5. lc_base_stable 94, 96 and def_idx -2 for several defs (lc_def_of 52); stack form needs vreg < 0 at lc_byte_leaf 141.
6. 338 with lc_range_ok 288-302 (writes, calls, asm, volatile, flags, returns in mask; MEM_READ allowed).
7. 338: c->hi != r, c->lo >= r, lc_range_ok 292 (jt_in) and 300; lc_def_of 52 for the single def. Gap: jt_in counts only JUMP, JUMPIF and switch tables, not IJUMP/asm goto labels (see Open).
8. 346.
9. NOTHING (the comment at 341 claims "mainline only"; nothing in the function or its caller tests the profile).
10. NOTHING (the pass is not gated on the target's endianness; the backend is little endian only).
11. 348-385.

**Tried.**
9. Not testable on the hosts (QEMU/board needed).
10. Not testable (only little-endian targets exist).
Other conditions attacked and "same" (all in out/): a3, a4, d1, d2, e1, f1 (stores, memcpy, volatile pointers, stack bytes of adjacent separate locals, big-endian order, 64-bit chains from two 32-bit halves, signed/zero extension of the 16- and 32-bit results, a store between loads in a branch).

**Open.**
- Labels reached only by computed goto / asm goto in the middle of a chain: is_jump_target is set but jt_in stays 0, so lc_range_ok accepts it. I found no valid program: with a label the chain operands become VAR vregs (not TEMP), and a statement-expression label needs a jump into an expression (clang rejects).
- Sign-extending 64-bit copies (SBFX/SAR/PACK64) are lowered before the pass and the code rejects them; the AND check `(uint32_t)kv == 0xff` in lc_low_byte_op ignores the upper mask bits of a 64-bit AND, but I could not make a 64-bit signed byte reach it as ASSIGN (a1, a2, b1, b2 "missed").
- Cortex-M23 (ARMv8-M baseline) faults on unaligned LDR; AGENTS.md lists M23 as a target.
- IROP_AUX_ALIGN4_OK stays set next to UNDERALIGN on the new operands; I did not follow the consumers.

## `lc_byte_leaf`

- hash: be1177e633
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Returns 1 and fills LcTerm (base, constant byte offset, load form) when temp V is, as a word, one zero-extended byte read from base+off; otherwise 0. `any_sign` is set once a low-byte mask (AND #0xff / UBFX 8@0) was crossed; then the load's sign no longer matters.

**Needs.**
1. V has exactly one def (a read of V anywhere sees that def's value) and the def is noted in lc_lo/lc_hi.
2. Unmasked (any_sign = 0): the def's result is zero-extended from 8 bits (unsigned byte load into unsigned dest, or copy of such a value). Masked: low 8 bits are what the def keeps.
3. Copies (ASSIGN/ZEXT) keep the low byte and, if unmasked, the zero extension, whatever their widths or signedness.
4. The mask op really cuts to 8 bits: AND with exactly 0xff in the whole constant, UBFX width 8 at lsb 0, immediate operand, no fused shift.
5. The byte load is a plain read: INT8 access, not volatile, not llocal/param/local-vreg, no hidden offset in the operand.
6. Stack form: a real StackLoc slot (vreg < 0), so base -1 + offset names one fixed byte.
7. Register base is the same value at every byte load: single-def TEMP, or a PARAM never written.
8. Indexed form: the index and scale are real immediates (no fused barrel shift), the byte offset idx<<sh is exact and does not overflow.
9. Depth bounded (no unbounded recursion over a cyclic def chain).
10. Every def it notes lies in the range that lc_range_ok checks (lc_note).

**Checked by.**
1. lc_def_of l.45-53 (def_idx -1/-2 give 0); lc_note l.112.
2. l.130-132 (zext), l.142 and l.154 (s and dst unsigned), l.176 (indexed dst unsigned), l.128 (source btype restricted).
3. l.127-134: sb restricted to INT8/32/64; zext computed from source read and dest type; recursion with the same any_sign.
4. lc_low_byte_op l.79-85 (UBFX kv == 8<<5 excludes HI_HALF; AND `(uint32_t)kv == 0xff` truncates a 64-bit constant: see Open); lc_plain_temp l.58 (no lval/llocal/local).
5. l.151, 154-156 (vreg form); l.140-142 (stack form incl. tcc_ir_access_is_volatile); the VREG operand has no offset field (tccir_operand.h).
6. l.140 (irop_get_vreg(s) < 0, !is_param, !llocal, tag STACKOFF).
7. lc_base_stable l.88-98 (called l.159, l.188). Same-ness across terms: lc_try_root compares bases.
8. l.174, l.181-183 (barrel_shifts), l.187-188 (shift and index bounds).
9. l.107 depth > LC_MAX_DEPTH.
10. lc_note l.112; the range itself is lc_range_ok / lc_try_root (c->hi == r), not this function.

**Tried.**
(All "same"; "attacked, not guarded", no proof.)
- 4. 64-bit AND with 0x1000000ff of a sign-extended byte, 8-byte chain (out/a1.c, h1.c f3 f5): "missed"/"same". The IR splits an i64 into `T1 PACK64 (T1 SAR 31)`, so the AND's source is a PACK64 and lc_byte_leaf returns 0 at it; the truncation `(uint32_t)kv` is not reachable from C today.
- 2, 3. Signed loads with (unsigned char) casts, `& 0xff`, `(unsigned short)` and 64-bit intermediates, sign-extending shapes (e1.c, h1.c, a3.c): same.
- 5. Volatile byte loads are not observable by output; not run.
- 6. Address-taken locals / arrays / struct members read after a call (c1.c, d1.c): same (stack leaf lines 138-150 ran).
- 7. Param advanced with p++ between loads, store through alias between loads, store after the chain, branch between loads, loop-carried pointer (g1.c): same.
- 8. Index with variable base offset, negative offset p[i-1] (e1.c f4): same.
- 10. Stores and branches inside the range: g1.c f2 f3 f7 f8.

**Open.**  `(uint32_t)kv == 0xffu` in lc_low_byte_op for a 64-bit AND is a latent wrong test: it accepts the constant 0x1000000ff. I found no C program that reaches it (PACK64 blocks it); an IR producer that ever feeds an INT64 signed load or sign-extending ASSIGN into it would miscompile. On x86_64 (LP64) a 64-bit signed byte load into an INT64 temp is likely reachable; not run (ARM only). Volatile and unaligned/device behaviour not judged. Aliasing through the static chain of nested functions not tried. Operand `aux`/UNDERALIGN not examined.

## `lc_def_of`

- hash: 5a6777a274
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the single instruction defining TEMP vreg VR, or -1 if VR is not a TEMP, out of range, undefined or defined more than once.

**Needs.**
1. VR is a TEMP with position inside def_idx.
2. The def is unique (def_idx -2 means several).

**Checked by.**
1. line 47-50 (type and range test).
2. line 52 (`>= 0` drops -1 and -2); uniqueness itself comes from the def scan in ssa_opt_load_combine.

**Tried.**  a2.c (little-endian 16/32/64-bit byte assembly from a pointer, indexed and fixed): same, 5 of 7 lines. Every failure answers -1, which makes callers give up.

**Open.**  Whether irop_dest_defines_vreg in the scan misses a defining form (not in this group).

## `lc_plain_temp`

- hash: 0635c23db7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts an operand that is a plain VREG read of a TEMP (no deref, llocal or local) and returns its vreg.

**Needs.**
1. Operand is a value read of a TEMP, not a dereference or address.

**Checked by.**
1. line 58-59, 61.

**Tried.**  a2.c: same, 7 of 8 lines; answering 0 is always safe.

**Open.**  The operand's btype is not checked here; callers check it (lc_word_read, byte leaf copy rules).

## `lc_note`

- hash: 585d660646
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Widens the chain's [lo,hi] instruction range to include index D.

**Needs.**
1. Every instruction of the chain is noted.

**Checked by.**
1. callers lc_byte_leaf and lc_collect call it right after lc_def_of for each def they visit.

**Tried.**  a2.c: same, 6 of 6 lines.

**Open.**  Base-pointer defs are not noted; they are single-def and precede the load by dominance.

## `lc_low_byte_op`

- hash: c9a7a24bb2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when Q is `AND x,#0xff` or `UBFX x,lsb0,width8` with x a plain TEMP, and gives x in *INNER.

**Needs.**
1. Op is AND/UBFX with an immediate src2.
2. src1 is a plain TEMP.
3. The mask is exactly the low byte (UBFX src2 = 8<<5, AND mask 0xff).

**Checked by.**
1. line 79.
2. line 82-83.
3. line 85.

**Tried.**  a2.c: same, 3 of 8 lines (the AND/UBFX form 81-85 not reached). Only the mask is on src2; an immediate in src1 (commuted AND) is rejected, which is safe.

**Open.**  Wider UBFX/AND inner reads: only the low byte is used, so the inner width does not matter.

## `lc_base_stable`

- hash: 5bbfd881b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when base vreg VR holds the same value at every point of the chain: a TEMP with exactly one def, or a PARAM never defined in the function.

**Needs.**
1. TEMP has a unique def.
2. PARAM has no def anywhere.
3. PARAM not modified through its address (a store would be a hazard in lc_range_ok).

**Checked by.**
1. line 94 (def_idx >= 0).
2. line 96 (param_def scan).
3. lc_range_ok masks out writes between lo and root; an address-taken PARAM lives in memory so a write needs a STORE/CALL, a hazard.

**Tried.**  a2.c: same, 6 of 9 lines. Address-taken PARAM written outside the range: harmless, since the value is the same across the range.

**Open.**  Whether a PARAM can change through asm with no hazard in the range: asm is an instruction hazard.

## `lc_word_read`

- hash: 543e730bd8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an operand reads its TEMP as a word: INT32/INT64, or unsigned INT8/INT16.

**Needs.**
1. A narrow signed read is rejected (it would sign-extend).
2. The def really zero-extends.

**Checked by.**
1. line 206.
2. lc_byte_leaf (zero-extension checks per step).

**Tried.**  a2.c: same, 3 of 3 lines.

**Open.**  INT64 read of a 32-bit def is accepted: lc_collect's ASSIGN/ZEXT rule rejects the signed widening.

## `lc_range_ok`

- hash: b569ad17a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  True when no instruction between chain start LO and root HI writes memory, calls, branches or is a join entered by a counted jump, so the byte loads can be replaced by one wide load at the root.

**Needs.**
1. No hazard (store, call, asm, ...) in (lo,hi).
2. No branch or no-fallthrough op in (lo,hi).
3. No counted jump target in (lo,hi], root included.
4. No uncounted entry (computed goto, asm goto) into the range.
5. JUMP ops skipped inside the range lead nowhere into it.

**Checked by.**
1. line 298-299 (mask keeps writes and calls).
2. line 300.
3. line 292 (jt_in from jumps, switch tables).
4. NOTHING: IJMP/asm-goto targets are not in jt_in.
5. lines 296-297 (a non-next JUMP's target is counted).

**Tried.**  Hidden entry: a label with address taken inside the chain. Chains consist of TEMPs, which only live inside one expression; a label there needs a statement expression, and jumping into it is invalid in gcc/clang. Dumped a loop program with a computed goto between byte loads (out/a1.c): its operands are VAR vregs, so no chain formed (judge: missed). a2.c (byte-assembly reads): same, 12 of 16 lines.

**Open.**  Whether another pass can turn VARs into TEMPs across a label so that a computed-goto entry becomes reachable.

## `lc_collect`

- hash: 0e40ead291
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Recursively collects shifted byte-load leaves (up to `LC_MAX_TERMS`) feeding a `TEMP` `v` at bit shift `sh`, stopping at `limit` and noting every instruction index in `[c->lo, c->hi]`.

**Needs.**
1. Recursion depth (`LC_MAX_DEPTH`), term count (`LC_MAX_TERMS`), and bit bounds (`sh < limit`, `sh + 8 <= limit`) are enforced, with `limit` clamped to `sh + bits` on 32-bit operations so narrow shifts cannot retain high bits.
2. `ASSIGN`/`ZEXT` never turns a signed 32-bit value into a 64-bit value without zero-extension (`!(q->op != ZEXT && bits == 64 && sb == INT32 && !src.is_unsigned)`).
3. `OR` and `SHL` operands are plain `TEMP`s read as words (`lc_word_read`), `SHL` shift `kv` is an immediate multiple of 8 in `(0, bits)`, and any fused `barrel_shift` is an `LSL` by a nonzero multiple of 8 on `OR` `src2`.
4. Leaf values are verified by `lc_byte_leaf` to be zero-extended single-byte loads (`any_sign = 0`).

**Checked by.**
1. `load_combine.c:213-214, 231-233, 271-272`.
2. `load_combine.c:237-248`.
3. `load_combine.c:222-229, 249-266`. Note `lc_low_byte_op` (`load_combine.c:85`) checks `(uint32_t)kv == 0xffu` on `AND`, which would ignore upper 32 bits of a 64-bit mask if a 64-bit `AND` ever fed `lc_byte_leaf` without `PACK64` (`out/lc_i64_mask.c` hit `PACK64` and was safely rejected).
4. `load_combine.c:274` (`lc_byte_leaf(c, v, 0, t, depth + 1)`).

**Tried.**  `out/lc_cover.c` (`same`, 43/54 lines: 16/32/64-bit combines); `out/lc_i64_mask.c` (`same`, 24/54 lines).

**Open.**  `(uint32_t)kv == 0xffu` in `lc_low_byte_op` (`load_combine.c:85`) does not check `(uint64_t)kv == 0xffull`, though `PACK64` on 64-bit sign extensions blocks it in practice.

## `ssa_opt_load_combine`

- hash: d7cb05be7a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Precomputes single-def maps (`def_idx`, `param_def`) and jump-target counts (`jt_in`), scans `OR` roots from back to front via `lc_try_root`, and rebuilds SSA on changes.

**Needs.**
1. `def_idx` and `param_def` record every instruction definition (and `def_idx` only accepts `TEMP`s with a single total definition including phis).
2. `jt_in` counts every non-fallthrough jump target (`JUMP`, `JUMPIF`, `SWITCH_TABLE`, `IJUMP`, `asm goto`) so `lc_range_ok` never merges byte loads across a join.
3. Reverse root scan updates `c.def_idx` when a root becomes a load and skips inner `OR`s whose results were consumed, then rebuilds SSA if `changed > 0`.

**Checked by.**
1. `load_combine.c:435-446`: counts instruction defs via `irop_dest_defines_vreg`, but NOTHING checks `def_phi_block` for `TEMP`s (so a `TEMP` with 1 phi + 1 instruction def looks single-def in `c.def_idx`, though `cprop` typically renames straight-line copies before `load_combine`).
2. `load_combine.c:423-434, 447-455`: counts `JUMP`, `JUMPIF`, and `SWITCH_TABLE`, but NOTHING scans `TCCIR_OP_IJUMP` or `TCCIR_OP_INLINE_ASM` (`asm goto`) targets (`out/lc_asm_goto.c`, `out/lc_ijump.c` did not trigger because `ssa.c` left locals as `VAR` in those functions).
3. `load_combine.c:459-475` (`tcc_ir_ssa_opt_rebuild(ctx)`).

**Tried.**  `out/lc_cover.c` (`same`, 48/68 lines); `out/lc_asm_goto.c`, `out/lc_ijump.c`, `out/lc_phi_base.c` (`same`, 55/68 lines).

**Open.**  `jt_in` omits `IJUMP`/`asm goto` and `def_idx` omits `def_phi_block`; no miscompile reproducer found because `ssa.c` leaves locals unpromoted (`VAR`) in `IJUMP`/`asm goto` functions and `cprop` folds straight-line copies.
