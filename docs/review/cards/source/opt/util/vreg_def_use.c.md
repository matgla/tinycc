# source/opt/util/vreg_def_use.c

## `vidx_slot`

- hash: 0d622a7cc9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps a VAR/TEMP/PARAM vreg to its slot in the count tables, or -1.

**Needs.**
1. vreg is a real vreg with no stray bits
2. position inside the type's range

**Checked by.**
1. line 39-40 (sign, type range, mask). The mask allows bit 28 (0xF<<28) where the type field is 3 bits at 29, so a vreg with bit 28 set aliases the plain vreg; unreachable, since irop_get_vreg never yields it and the callers pass decoded vregs. Nit.
2. line 43

**Tried.**  p1.c ran all lines; no wrong answer.

**Open.**  Bit-28 aliasing only for a hand-made vreg passed to tcc_ir_vreg_index_defs.

## `vidx_add`

- hash: 71b1b1de2c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds sign to one saturating count unless it is already MANY.

**Needs.**  1. a count at MANY stays MANY
2. removing from 0 must not look like a small count

**Checked by.**  1. line 48
2. line 49: 0-1 wraps to 0xFFFF = MANY, conservative

**Tried.**  p1.c.

**Open.**  nothing

## `vidx_account`

- hash: c56624af0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds or takes back one instruction's def, use and accumulator counts and the single-def position.

**Needs.**
1. the operands counted are the ones the fallback scans count (dest, src1, src2 once each, accum)
2. def_at is valid only when the count is exactly 1 and the def is known
3. a caller that rewrites an instruction takes back the old share and adds the new one

**Checked by.**
1. lines 58-72 mirror tcc_ir_op_dest_is_vreg / src1 / src2 / accum_vreg; v2 != v1 matches the scan's one use per instruction
2. line 64: -1 after any take-back, i only when the count just became 1
3. NOTHING here; callers: shift_pair_ubfx.c, bitfield.c, copy_source_load_fwd.c (unnote, rewrite, note; BFI/UBFX/SHR/OR share the cfg {1,1,1})

**Tried.**  Read the three callers that rewrite between unnote and note; p1.c (shift pair, BFI, MLA, redefined temp) gave 'same'.

**Open.**  Under-count by a rewrite outside the three callers is not looked at; a NOP set before unnote leaves a stale over-count (conservative).

## `vidx_build`

- hash: 8d68b75a8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sizes the tables from the vreg counters and counts every instruction.

**Needs.**
1. every vreg position is below next_* + 1
2. def_at is read only when a count is 1

**Checked by.**
1. lines 80-82 give +1 slots per kind; vidx_slot bounds by base
2. line 64 sets def_at at the same time the count becomes 1

**Tried.**  p1.c.

**Open.**  A vreg position above next_* would be dropped to -1 (scan fallback), not miscounted.

## `vidx_get`

- hash: 3f1c5165f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the index when built for the current instruction count, building it from the third query on, else NULL.

**Needs.**
1. n unchanged means the IR unchanged, or the caller called dirty/note

**Checked by.**
1. line 100 compares only the count; passes that change ops in place must call dirty or note: self_copy.c, struct_arg_split.c, const_string_fold.c, ssa.c do; copy_source_load_fwd, shift_pair_ubfx, bitfield use note/unnote

**Tried.**  p1.c.

**Open.**  Other in-place edits inside an open window were not enumerated.

## `tcc_ir_vreg_index_open`

- hash: ba07569c43
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates an index if none is open; returns 1 when it did.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_vreg_index_dirty`

- hash: 798bc5c60f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks the index unbuilt and resets the scan count.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_vreg_index_unnote`

- hash: c716e86b56
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Takes back instruction idx's share of the counts if the index is built.

**Needs.**
1. called while the instruction still has its old operands and op
2. idx < n

**Checked by.**
1. NOTHING in the function; the three callers do it first
2. line 130

**Tried.**  Callers read.

**Open.**  nothing

## `tcc_ir_vreg_index_note`

- hash: ed24640c5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds instruction idx's share of the counts if the index is built.

**Needs.**
1. called after the rewrite is complete
2. idx < n

**Checked by.**
1. NOTHING in the function; callers note after the set_src calls
2. line 137

**Tried.**  Callers read.

**Open.**  nothing

## `tcc_ir_vreg_index_close`

- hash: 6e4ad9ab3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the index if this caller opened it.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_vreg_index_defs`

- hash: ef2d664145
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the exact def count of a vreg, or -1 when not known.

**Needs.**
1. count is exact when not MANY

**Checked by.**
1. lines 153-156 with vidx_get validity

**Tried.**  p3.c (added at verification: bitfield masks of temporaries, an IV loop, a 64-bit compare of a narrow value; callers of tcc_ir_vreg_has_single_def): same at every level, 5 of 6 lines ran (not 156). Reads as consistent with has_single_def's scan.

**Open.**  Line 156 not run.

## `tcc_ir_find_defining_instruction`

- hash: 602f4dce8b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the last def of vreg before before_idx, using the index when the def is unique.

**Needs.**
1. a count of 0 means no def anywhere
2. a count of 1 with def_at is the only def, so it is the last one iff below before_idx
3. index and scan agree on what a def is

**Checked by.**
1. line 168
2. line 170-171; a def at or after before_idx gives -1 like the scan
3. dest cfg bit and masked raw word (scan) against irop_get_vreg (index); both count a store's address dest

**Tried.**  p1.c: ran the walk and the single-def path.

**Open.**  Lines 162, 169 not run.

## `tcc_ir_vreg_coalesced`

- hash: bbfa7cd10c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the vreg's interval has a coalesce member.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  p2.c (added at verification: 64-bit shifts by >= 32 with a dead high half, shift64_dead_half): same at every level, 5 of 7 lines ran (not 187, 191).

**Open.**  nothing

## `tcc_ir_vreg_has_single_use`

- hash: 67ceffa4d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when exactly one instruction other than exclude_idx reads the vreg as src1/src2 and none as accumulator.

**Needs.**
1. index count equals what the scan counts
2. the excluded instruction's share is removed exactly
3. an accumulator read means not single

**Checked by.**
1. line 201-211 vs 217-243; same-vreg src1==src2 counted once on both
2. lines 208-209 mirror the scan skipping exclude_idx
3. line 211 accs == 0, line 232-234

**Tried.**  p1.c ran the scan (18 of 28 lines); p3.c (added at verification) ran the index branch 203-211 (24 of 28 lines, not 197, 233-234, 241): same.

**Open.**  Lines 197, 233-234, 241 not run; a NOP exclude_idx is skipped on both sides.
