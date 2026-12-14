# source/ir/tccir_operand.h

## `irop_is_local_w`

- hash: c50946bbb3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a STACKOFF tag or IROP_NONE (documented: NONE reads as local).

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  trivial: no program

**Open.**  nothing

## `irop_is_const_w`

- hash: a8d0f25f24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bit-table test on the raw tag: IMM32, F32, I64, F64, SYMREF (and NONE, whose raw tag is 7) are const; 0xF4 bits 2,4-7 match the tag numbers.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  trivial: no program

**Open.**  nothing

## `irop_is_sym_w`

- hash: 7aa534ede7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for raw tag SYMREF unless the word is IROP_NONE.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  trivial: no program

**Open.**  nothing

## `irop_access_is_volatile`

- hash: a05d01dc22
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Volatile unless the NONVOLATILE aux bit is set; a missing mark answers yes, the safe side.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  trivial: no program

**Open.**  nothing

## `irop_access_alias_ptr`

- hash: b5e32628b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the 6.5p7 alias-class aux bit is set; a missing mark answers no, so the LICM hoist is not licensed.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  trivial: no program

**Open.**  nothing

## `irop_carry_access_marks`

- hash: eddba5fba2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites base->aux for a fused access: UNDERALIGN is ORed from base and deref, ALIGN4_OK/NONVOLATILE/ALIAS_PTR are copied from deref, ALIGN4_OK is dropped if UNDERALIGN.

**Needs.**  1. NONVOLATILE and ALIAS_PTR on the result describe the deref only, never stale bits of base.
2. ALIGN4_OK never coexists with UNDERALIGN.
3. The deref passed is the access operand (LOAD src / LOAD_INDEXED dest / STORE dest).
4. All four aux bits are covered (mask 0xf).

**Checked by.**  1. lines 283, 288 overwrite the bits from deref.
2. lines 279-282.
3. caller ssa_opt_arm.c: shl-add load fold (line 431 picks load_src or load_dest by op), store fold (570 passes store_dest).
4. lines 279-289 handle bits 1,2,4,8 and line 289 masks.

**Tried.**  a1.c-a3.c (judge, same, 9/9 lines ran): narrow, packed 16/32/64-bit and volatile indexed accesses, load and store; hosts and tcc all levels agree.

**Open.**  Callers other than the two in ssa_opt_arm.c were not read; the report licm-hoists-volatile-slot-read.md concerns licm, not this transfer.

## `irop_indexed_load_dest`

- hash: c3a6a99f88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Narrows *dest to a narrow (8/16-bit) deref's btype and signedness and returns 1; returns 0 when the indexed form cannot express the load (wide deref with narrow dest); otherwise leaves dest alone.

**Needs.**  1. For a narrow deref the register result equals the original LOAD's (extension identical).
2. A narrow dest over a wide deref is refused.
3. A non-narrow dest/deref pair of unequal type (INT64/float vs INT32) must not be rewritten into a different width.
4. Callers check 64-bit width themselves.

**Checked by.**  1. lines 306-307 (LDRB/LDRH/LDRSB/LDRSH extend to the word).
2. line 305.
3. NOTHING in this function: a non-narrow deref returns !d_narrow whatever the other btype is.
4. ssa_opt_arm.c: ssa_gen_arm_fuse_load_through_add_imm rejects INT64/FLOAT64 dest at 744-748; the shl-add fold has no such test seen.

**Tried.**  3: a1.c (cast-narrowing loads 8/16 signed/unsigned, with shl+add and add-imm), a2.c (packed long long/double/ushort arrays) judged same at all levels; frontend always splits the width change into a separate cast, so a dest/deref mismatch did not arise.

**Open.**  A narrow deref with a wide non-int32 dest (INT64/FLOAT) would be silently narrowed to 8/16 bits; not constructible from C in the programs tried. Line 305 not run by a1.c but run by a2.c.

## `irop_get_vreg_w`

- hash: 978f7e217f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes a raw word to a vreg number: -1 for no vreg or NONE, -(n+1) for a negative sentinel position, else the type|position encoding.

**Needs.**  1. Type 0 means no vreg.
2. IROP_NONE (type NEG) gives -1, not a sentinel.
3. A NEG word whose position has all sentinel bits gives a small negative register id.
4. Same results as the out-of-line copy in tccir_operand.c.

**Checked by.**  1. line 448.
2. line 452.
3. line 454-455.
4. NOTHING (comment says they match; the two bodies were not diffed).

**Tried.**  4: tccir_operand.c:1925 copy was only seen in the caller listing, not compared; all judge programs ran every line with agreeing output.

**Open.**  Whether the two copies are identical is open.

## `int32_t`

- hash: 7cad7d8877
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  irop_get_vreg(op): applies irop_get_vreg_w to op.vr.

**Needs.**  none beyond the types

**Checked by.**  nothing to check (trivial)

**Tried.**  trivial: no program

**Open.**  nothing

## `irop_get_tag_w`

- hash: 1050c2b1ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Raw tag, except that IROP_NONE (raw tag 7, all bits set) reports IROP_TAG_NONE.

**Needs.**  1. NONE is told apart from a real SYMREF.
2. Any other word returns its 3-bit tag unchanged.

**Checked by.**  1. line 563 via IROP_W_IS_NONE (all word bits set, aux/flags masked in SMALL_QUAD).
2. line 563.

**Tried.**  nothing needed: every operand shape ran in a1-a3 with agreeing results.

**Open.**  A real SYMREF word with every other word bit set (vreg -16 of type NEG, lval, btype 7) would be read as NONE; not reachable from C as far as read.

## `irop_is_none_w`

- hash: 5465e9bd88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when irop_get_tag_w gives NONE.

**Needs.**  1. Exactly the NONE word answers yes.

**Checked by.**  1. via irop_get_tag_w line 563.

**Tried.**  nothing needed

**Open.**  same open point as irop_get_tag_w: a SYMREF word identical to NONE.

## `irop_get_btype_w`

- hash: 1f6a0f1bed
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The 3-bit btype, except that NONE (btype field 7 = INT16) reports INT32.

**Needs.**  1. NONE reads as INT32.
2. A genuine INT16 operand is not mistaken for NONE.

**Checked by.**  1. line 572.
2. only through IROP_W_IS_NONE needing every bit set (tag 7, vreg NEG sentinel low bits 0xF).

**Tried.**  2: a1.c/a3.c use INT16 loads and stores heavily, all agree.

**Open.**  An INT16 SYMREF operand with vreg -16 would alias NONE; not constructed.

## `irop_is_vreg_value_w`

- hash: 3fa70e94ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the word is a vreg operand holding a value: a VREG tag that is not an lvalue, or a vreg-backed STACKOFF lvalue; false for no vreg or llocal.

**Needs.**  1. No vreg gives 0.
2. llocal gives 0 (only NONE, already vreg -1).
3. VREG tag lvalue (a dereference) gives 0.
4. A STACKOFF with vreg type 0 (direct slot) is not counted.

**Checked by.**  1. line 594.
2. line 594.
3. line 598.
4. line 599 via irop_get_vreg < 0 at 594 (type 0 gives -1).

**Tried.**  nothing needed beyond a1-a3 (8/8 lines ran, same).

**Open.**  Callers were not listed in code.md.

## `irop_dest_defines_vreg_w`

- hash: f6e5acc553
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when writing this dest defines a vreg: a non-lvalue VREG tag, or a vreg-backed STACKOFF lvalue that is not llocal.

**Needs.**  1. No vreg gives 0.
2. A VREG lvalue (store through pointer) does not define the vreg.
3. Other tags give 0.
4. Agrees with irop_is_vreg_value_w on the same word.

**Checked by.**  1. line 612.
2. line 616.
3. line 619.
4. NOTHING compared: the two differ only in llocal handling, equal in effect because llocal implies NONE (vreg -1).

**Tried.**  4: read both bodies; judge same (9/10 lines, 618 not reached by a1-a3).

**Open.**  Line 618 (a non-VREG, non-STACKOFF tag with a vreg) not run.
