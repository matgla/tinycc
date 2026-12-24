## `bfun_try_one`

- hash: 8594ce67f0
- status: draft
- report: bitfield-unit-narrow-takes-deref-for-word.md, bitfield-unit-narrow-misses-store-indexed-base.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  A load, mask, merge and store of a whole global word that replaces one aligned byte or halfword becomes a narrow load
and a narrow store of that unit.

**Needs.**
1. The load, the clear, the merge and the store are in one straight-line region.
2. Nothing between the load and the store writes the word.
3. Every matched operand is the value of the temp, not the memory it points to.
4. Neither access is volatile.
5. The load and the store name the same word.
6. Every read of the loaded word is the clear or an extraction of exactly this unit.
7. The stored value fits the unit, or is cut by an AND with the unit's mask.
8. The stored value is still the same at the store.
9. Each temp that is removed has no other definition and no other reader.

**Checked by.**
1. `is_jump_target` and `bfun_region_break` in the scan from `li` to `si`.
2. `bfun_region_break`: calls, STORE not to a local, indexed, post-increment, block copy, asm. An ALU or FP result put straight
   into a global or through a pointer: NOTHING.
3. NOTHING (report).
4. `wr->sym->type.t & VT_VOLATILE`. A volatile member or element: NOTHING in this function; `tcc_ir_access_is_volatile` is not
   asked, only `global_deref_cse` (the usual producer of the load) asks it.
5. `bfun_same_word`: same `Sym *`, addend, INT32.
6. The loop over all instructions with `bfun_reads`; `bfun_match_op_imm`. `bfun_reads` looks at the fourth operand of MLA only, and
   not at the base of STORE_INDEXED.
7. `bfun_match_op_imm` for AND `fmask`. Else `bfun_fits_in_width`, whose SHR case does not ask for a 32-bit source: NOTHING (report).
8. The redefinition scan from `live_from` to `si`, in index order. A path laid out outside that range, or a write through a
   pointer between `live_from` and `li`: NOTHING.
9. `bfun_sole_def`; `bfun_sole_use` for all reads but the base of STORE_INDEXED: NOTHING (report). The extraction's `ta` is checked for one use, not for one definition.

**Tried.**
- 2: `unsigned t = g; *q += 0x100; g = ...`, `(*q)++`, `*r = x` : right, but `t` stayed a VAR loaded by LOAD, so the pass never
  looked. The condition is not tested. In these dumps the sum went through a temp and a STORE.
- 4: `d.a += x` and `d.a = x` on a volatile member, a volatile struct, array and nested struct: not narrowed (the two loads stay;
  for `=` the read is the AND's own operand, with no ASSIGN to start from).
- 8: `b = v & 255; v += 9;` before the load: right, `b` is a VAR. The same with the load and `v += 9` in a loop after `b`: right, `b`
  is a VAR there too. A mask in a TEMP before a loop that changes its source was not built.
- 3: the merged word used as an address, `g = *(unsigned *)(...)`: right, the read is a LOAD of its own, so the OR's result does not
  reach the STORE. `sq`'s source is not tested for `is_lval`.
- 4: a volatile member read by an inlined function: not narrowed, the read is a LOAD into a VAR, not an ASSIGN.
- 7: a 64-bit sum cut by `& 255`: right, the pass ran, but an ASSIGN (the cast) stands between the AND and the SHL, so the AND was kept.

**Open.**  A program for condition 2 (the ALU write must be sequenced in C and still lie between the load and the store).
Fourth operands of UMAAL, FMA and SMLA* were not tried; whether they exist before this pass was not checked. Where
`is_jump_target` is set for switch tables and `asm goto` was not traced here. In `bfun_fits_in_width` only SHR was attacked; the
other cases with 64-bit operands, and `is_unsigned` with INT8/INT16 on a register operand, were not.

- verified: Claude Opus 5.5, 2026-12-03: the report is right and reproduced; 7 and 9 were called checked and are bugs (a 64-bit SHR
  source, the base of STORE_INDEXED). The other lines were compared with the code; the first author's programs for 2 and 4 were not
  run again, and `is_jump_target` was not traced.

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; 6c1e58efc3): `bfun_fits_in_width`'s SHR case now bounds `k` by the source operand's width (64 for an INT64 source, else 32). 32-bit sources keep the old rule; narrower btypes live in 32-bit registers, so 32 is right for them. Correct.

## `bfun_is_temp`

- hash: f2ccb6b2f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when vr is a non-negative TEMP vreg.

**Needs.**  none beyond the types.

**Checked by.**  none needed.

**Tried.**  -

**Open.**  nothing

## `bfun_imm`

- hash: 288c664d51
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the immediate of a non-symbol immediate operand, else 0 with *ok cleared.

**Needs.**
1. non-immediate or symbol-address operand sets *ok=0
2. caller must read *ok (it is only cleared, never set)

**Checked by.**
1. line 74
2. callers: line 229 tests !ok, 282/294 test ok, 405 tests ok after the call; line 229 compares the value first but also tests ok, fine

**Tried.**  -

**Open.**  *ok is not initialised here; every caller initialises it to 1.

## `bfun_unit_of_mask`

- hash: c69ccf6352
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts a mask that is exactly one aligned byte or halfword and returns its lsb and width.

**Needs.**
1. mask equals 0xFF<<8k or 0xFFFF<<16k exactly
2. outputs written only on success

**Checked by.**
1. lines 86 and 93 (exact equality)
2. lines 88-90, 95-97

**Tried.**  -

**Open.**  nothing

## `bfun_same_word`

- hash: f40a33b133
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if two operands are the same non-local INT32 global lvalue (same symbol and addend).

**Needs.**
1. both SYMREF lvalues, non-local
2. both 32-bit
3. same sym and addend
4. same sym pointer means same object (aliases are different syms)

**Checked by.**
1. lines 105-108
2. line 109
3. line 113
4. NOTHING for aliases; safe in the use: a store through an alias symbol is a non-local STORE and bfun_region_break stops the scan (line 150), so a miss only returns 0

**Tried.**  Alias reasoning only: a store via an alias symbol between load and store ends the region (bfun_region_break). Not run: no program reached the rewrite for such a shape.

**Open.**  volatile of the store's own symbol is checked only on the load's symbol (line 345); the sym is the same so equivalent.

## `bfun_region_break`

- hash: 916a0ec455
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an instruction ends the straight-line region or may write memory the word lives in.

**Needs.**
1. every control-transfer op, call, asm, setjmp/longjmp op stops the scan
2. every non-local memory write stops it
3. ops that write memory but are not listed (e.g. STORE_INDEXED is listed; other store-like ops) are covered

**Checked by.**
1. lines 123-146
2. lines 147-151 and 131-133
3. NOTHING beyond the listed ops; ops with side effects on memory other than the listed ones (atomics, memcpy builtins as FUNCCALL) are calls or listed

**Tried.**  Read the op list against irop_config: no unlisted memory writer found; hidden entries are caught by is_jump_target in the caller (line 357).

**Open.**  Whether atomic/fence/builtin ops have dedicated IR ops not in the list was not checked.

## `bfun_reads`

- hash: 5198733825
- status: draft
- report: bitfield-unit-narrow-misses-store-indexed-base.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts the reads of vr in one instruction: src1, src2, MLA accumulator, and an lvalue dest.

**Needs.**
1. every operand slot that reads a vreg is counted
2. a plain dest is not a read

**Checked by.**
1. lines 165-175 (MLA at 169); ops with extra pooled operands (calls, asm, SWITCH_TABLE) are region breaks or not matched
2. line 174 d.is_lval

**Tried.**  -

**Open.**  STORE_INDEXED base use is invisible here: open report bitfield-unit-narrow-misses-store-indexed-base.md.

## `bfun_sole_use`

- hash: 2584ee2735
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the only instruction reading vr, or -1 if none, several, or one reading it twice.

**Needs.**
1. counts every read across the function
2. skips NOPs only

**Checked by.**
1. via bfun_reads (same blind spots)
2. line 186

**Tried.**  -

**Open.**  nothing

## `bfun_sole_def`

- hash: a83742e674
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the only instruction defining vr, or -1.

**Needs.**
1. every defining instruction counted, including VAR-as-itself stack lvalues
2. STORE_INDEXED excluded because its dest is a base read

**Checked by.**
1. lines 207-212 via irop_dest_defines_vreg
2. line 207

**Tried.**  -

**Open.**  Defs not expressed as a dest slot (call results, asm outputs, MLA accum) were not inspected.

## `bfun_match_op_imm`

- hash: c1bb0b727f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If instruction idx is `dest <- src OP #imm` with a TEMP non-lvalue dest, returns dest vreg, else -1.

**Needs.**
1. op and src1 vreg match
2. src2 is an immediate equal to imm
3. no barrel shift folded on the instruction
4. dest is a temp, not lvalue
5. dest is single-def (not checked here)

**Checked by.**
1. lines 224-226
2. line 229
3. line 231
4. lines 233-236
5. NOTHING; callers: line 509 uses ta whose sole use is checked at 512, a second def of ta outside the straight-line region cannot reach j

**Tried.**  Reasoned that a second def of ta cannot reach the use inside a jump-target-free region.

**Open.**  bf1.c (verifier: `g = (g & ~255u) | ((x >> 24) | ((g << 24) >> 24))`, a halfword XOR form, an AND/OR form and an immediate) reached the rewrite: judged same. Lines 230-234 (barrel shift, non-temp dest) not run.

## `bfun_fits_in_width`

- hash: f4819611ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Conservatively proves the value of op lies in [0, 2^width).

**Needs.**
1. immediates in range
2. unsigned narrow loads carry their range
3. non-lval vreg only, single-def, no barrel shift
4. ASSIGN/AND/OR/XOR/SHR/UBFX rules are sound for the operand width (SHR uses source width 32/64)
5. dest narrowing or sign of an ASSIGN does not change the value

**Checked by.**
1. lines 249-253
2. lines 255-257
3. lines 258-266
4. lines 271-299
5. NOTHING for ASSIGN dest btype (line 272 ignores the dest's own type)

**Tried.**  Programs p2.c (judged: same): sign-extending casts (signed char)(a&0xff), (short) and an arithmetic shift, and a subtraction value; the value reached fits_in_width but the unfit shapes returned 0 (default), so the rewrite was never reached.

**Open.**  ASSIGN into a narrow SIGNED dest of an in-range immediate/value: the front end folds such casts, so a program was not found. The rewrite (commit) was reached by no program of Sonnet's; bf1.c (verifier: `g = (g & ~255u) | ((x >> 24) | ((g << 24) >> 24))`, a halfword XOR form, an AND/OR form and an immediate) reached the rewrite: judged same. The shape the pass wants is only produced for fields in a struct with non-zero word addend (tests/ir_tests/420, 997).

## `bfun_nop`

- hash: 542dec080f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns instruction idx into a NOP.

**Needs.**  none beyond the types.

**Checked by.**  none needed.

**Tried.**  bf1.c (verifier) ran all its lines: same.

**Open.**  nothing

## `bfun_to_assign`

- hash: 1ae6eef452
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites instruction idx into `dest <- src [ASSIGN]` keeping its dest, with a freshly pooled operand pair.

**Needs.**
1. ASSIGN has dest+src1 layout
2. new pool entries do not alias old operands
3. src's btype fits dest

**Checked by.**
1. lines 314-319
2. line 315-318 appends at the end of the pool
3. caller: line 527 passes an INT32 unsigned tv_val into an extract dest

**Tried.**  bf1.c (verifier) ran all its lines: same.

**Open.**  The old operand slots remain in the pool (leak only).

## `bfun_unit_operand`

- hash: 1807f28208
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the narrow unsigned SYMREF lvalue for byte lsb/8 of the word.

**Needs.**
1. sym and addend taken from word
2. addend + lsb/8 is little-endian byte offset
3. btype matches width
4. result unsigned lvalue

**Checked by.**
1. line 326-327
2. line 327 (ARM Thumb is little-endian)
3. line 328
4. line 330

**Tried.**  bf1.c (verifier) ran all its lines: same.

**Open.**  sr is not NULL-checked here: callers already did at line 344.

## `tcc_ir_opt_bitfield_unit_narrow`

- hash: 81a0591b7f
- status: draft
- report: bitfield-unit-narrow-takes-deref-for-word.md, bitfield-unit-narrow-misses-store-indexed-base.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs bfun_try_one at every instruction when the pass is enabled and returns the number of rewrites.

**Needs.**
1. instruction count read each iteration so rewrites keep indices valid
2. each rewrite only NOPs, never inserts

**Checked by.**
1. line 553 (re-read each time)
2. bfun_try_one commit section only changes pool/ops

**Tried.**  -

**Open.**  The driver relies on the caller to compact NOPs after (function_pipeline.c line 230).
