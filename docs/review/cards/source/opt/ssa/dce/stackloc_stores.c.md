# source/opt/ssa/dce/stackloc_stores.c

## `dce_dead_stackloc_stores`

- hash: ee3aed3a23
- status: draft
- report: none
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03
- kind: rewrites

**Says.**  Turns into NOP every STORE to an anonymous StackLoc (vreg < 0, not a VAR/TEMP slot) whose bytes no instruction in the function can read, and returns the number removed.

**Needs.**
1. Nothing reaches the frame through a channel the pass does not scan (static chain, trampolines, SET_CHAIN, INIT_CHAIN_SLOT).
2. Every direct read of a slot byte is seen: an operand in src1, src2 or the accumulator with the right width (lval), or the whole stored range (struct, complex, non-lval address).
3. Operand positions outside src1/src2/MLA accum do not hold a slot read (other accumulators, SELECT's 4th slot, a dest that is an address).
4. Every address escape of a slot marks every byte any store could write.
5. An Addr into a TEMP counts as no escape only when that TEMP has no use left; the use list must not hide a use.
6. An instruction skipped because its dest TEMP is dead is really without effect.
7. A store's byte test covers every byte it writes.
8. A volatile store is never removed.
9. Offsets identify slots: one byte has one (sym, offset).
10. A hash collision may only add reads, never hide one.

**Checked by.**
1. 107-113.
2. 152-174 with sl_mark_op 79-99.
3. 171-174 for MLA. FMA, UMAAL, SMLA* are made by `opt/ra/*_fusion.c` after SSA; SELECT's 4th slot is a condition token (comment at lbt_operand_slot, config.c); a frame slot as the dest of STORE_INDEXED or BLOCK_COPY is
   written, not read. Kept by pass order and operand layout, not by a line here.
4. sl_mark_range 60-72, range from 115-134, plus 8 bytes: enough for every store width sl_access_width knows.
5. sl_temp_has_live_uses (dce_common.c:29-42): a TEMP above vinfo_cap counts as used (33), any phi use counts, a use by a NOP does not. The address of an asm output is recorded by its ASM_INPUT marker.
6. 144: ssa_opt_has_side_effects; the result is in a TEMP nobody reads.
7. 190-198. Scalars: yes. A STRUCT dest is tested at byte 0 only and a complex dest with its component's width: **NOTHING**, if such a STORE exists here.
8. 200: dce_instr_reads_volatile begins with tcc_ir_instr_access_is_volatile.
9. 122: STACKOFF operands without a vreg; the symref branch (33-36) was never needed.
10. SL_SET only adds bits; offsets are taken modulo 2048, which divides 2^32, so negative offsets hash alike in both places.

**Tried.**
- 7, stores of complex, struct, 64-bit, double through union and brace initialisers, read by one part: out/s2_wide.c: same, no STRUCT or complex STORE to an anonymous slot arises (the front end splits them into words).
- 3, 5, 6, MLA accumulator from a slot, selected pointers, dead values, pointer loops: out/s2_dead.c runs 172-173 and the removal 201-202: same.
- 2, 9, packed, overlapping, inlined copies, array ends, volatile struct: out/s2_dead2.c: same.
- 2, memory operands of inline asm: out/s2_asm_mem.c, out/s2_asm.c, s2_asm3.c to s2_asm5.c: hit, but not here: codegen takes the operand's address from a temp that is gone (asm-memory-operand-loses-its-address.md).
- Lines 108, 112, 149, 161 and 184-185 were judged through the test corpus only: 108 ran for 93 files, 112 for 79, 149 for 124; 185 never.
- First reading, 25 programs: partial reads, punning, escapes, > 2048 bytes, VLA, setjmp: same. Its hit c1.c is complex-select-stores-dropped.md, another pass.

**Open.**  Item 7 for STRUCT and complex dests: no such STORE seen, no line that forbids it; a test `!= STRUCT && !is_complex` at line 184 would close it.

## `sl_get_offset`

- hash: 61b2c1d896
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the (symbol, offset) key of a stack-location operand: the SYMREF's sym and addend, else the stack offset with sym NULL.

**Needs.**  1. A non-SYMREF op is a STACKOFF whose offset decodes the same for every btype of the same slot (STRUCT reads int16 aux_data, others int32 imm32).
2. Stores and reads of one byte give one key.

**Checked by.**  1. NOTHING here; the callers only pass sl_is_anon_stackloc ops. STRUCT offsets are int16 by construction (tccir_operand.h:147), so a slot beyond +-32K would differ between STRUCT and scalar views; irop_retype_scalar keeps the payload consistent.
2. Same function for stores (line 189) and reads (line 86).

**Tried.**  Struct/scalar mixes on small frames (p1, p2, p3 in out/): same.

**Open.**  Frames over 32 KiB with a STRUCT operand not tried.

## `sl_access_width`

- hash: 52d95d88bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of a scalar access from its btype (1, 2, 4, 8, default 4).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types: over-approximating a width only keeps more stores; default 4 for INT32/FUNC/STRUCT. A STRUCT store gets width 1 from the caller (line 190), not from here.

**Tried.**  nothing (trivial)

**Open.**  nothing

## `sl_mark_read`

- hash: 2ffc6728de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the hash bits of `width` consecutive bytes from off.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (hash collisions only add bits, so stay safe).

**Tried.**  nothing (trivial)

**Open.**  nothing

## `sl_mark_range`

- hash: f09aa25e5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every byte from min_off to max_off+8 as read, or sets the whole bitmap when the span exceeds 2048 bytes.

**Needs.**  1. Every store offset lies in [min_off,max_off] and a store is at most 8 bytes, so all tested bytes are inside the marked range.
2. min/max cover the stores of the same sym.

**Checked by.**  1. dce_dead_stackloc_stores lines 106-124 compute min/max over all anonymous STORE dests, and a store tests off..off+width-1 with width<=8.
2. NOTHING: min/max span all syms, a superset, which is safe.

**Tried.**  p3.c big array (3000 bytes, reaches the memset path) and small ranges: same.

**Open.**  nothing

## `sl_is_anon_stackloc`

- hash: 4876e7a063
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a local operand whose vreg is negative, i.e. a direct StackLoc.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types: answering no for a read operand would be unsafe, but it is the operand model's definition of a direct slot.

**Tried.**  nothing (trivial)

**Open.**  Whether a vreg-backed spill operand can alias a StackLoc was not examined.

## `sl_mark_op`

- hash: cfa6f7f9ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the bytes a src operand reads: an lval scalar reads its width, a struct or complex lval or an address-of marks the whole store range.

**Needs.**  1. A scalar lval reads exactly sl_access_width bytes.
2. Address-of, struct and complex reads may touch any stored byte, so they mark the whole range.
3. Reads through a non-anonymous pointer are not this function's concern.

**Checked by.**  1. line 89-93: width from btype; complex/struct excluded.
2. lines 94-97.
3. NOTHING here: a pointer derived from an Addr[StackLoc] marks the range at line 97, except the dead-TEMP skip at lines 156-163 of the caller.

**Tried.**  p1-p3 covering struct copies, complex-free scalars, 64-bit halves viewed through int*, address-taken arrays: same. Struct STORE dest tests only 1 byte (caller line 190); a partial scalar read of its tail would look dead, but I found no program producing a STRUCT-btype STORE to a stackloc.

**Open.**  A STRUCT STORE to an anonymous slot with only a later field read was not reproduced; the caller (line 190) is the place to check.
