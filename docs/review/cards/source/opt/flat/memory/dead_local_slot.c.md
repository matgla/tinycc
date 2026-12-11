# source/opt/flat/memory/dead_local_slot.c

## `tcc_ir_opt_dead_local_slot_elim`

- hash: ea9466cf1c
- status: draft
- report: dls-nontame-extent-ends-at-next-slot-offset.md, dls-vreg-slot-offset-below-seed.md, known-bits-var-address-lost-over-call.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  NOPs stores (STORE, BLOCK_COPY, write-through memset/memcpy/memmove) to frame slots that no later read can see, using a table of address-taken ("tame") slots and positional read ranges lv.r[].

**Needs.**
1. The function has no static chain, no captured vars, no computed jump / setjmp chain slot (parent frame invisible).
2. Position order (read.pos > store.pos) means "executed after" only in a forward-only CFG; with any back-edge, switch table or asm goto every overlapping read counts.
3. Every read of a slot is a direct StackLoc lval (lv.r[]), a recorded memcpy source, or a deref through a vreg that makes the slot non-tame; no indexed/postinc load goes unseen.
4. Every use of an address-of-local that is not provably harmless (CMP, ADD imm, write-call PARAM0, bounded memcpy source, dead escape) marks the slot non-tame; derived addresses (ASSIGN/ADD/SUB chains, VAR copies) are followed; any other op using the derived vreg (MUL, AND, SELECT, RETURN, call arg) poisons.
5. A non-tame slot's reach is its whole frame object, so a deletion elsewhere must not overlap that object ([ns, ts.end)).
6. A tame table offset is the start of an allocation (used for ts.end and the "[slot, slot_end)" read).
7. A vreg derived from a slot reaches only bytes at or above the recorded slot offset (memcpy source read from slot up; memset-through-vreg test `off+width > slot`).
8. A volatile access, or a mem* call whose result is used, is never deleted.
9. Widths: a store/read width comes from the operand's btype (complex x2, struct = unknown -> poison or bound to frame top); a wider read overlapping counts.
10. A TEMP deref with unknown slot poisons all (has_unknown_deref), except provably external (param-derived) pointers.
11. The memcpy source is bounded only when the size is an immediate; otherwise non-tame.
12. A vreg slot with two possible slots (AMBIG) poisons all or reads the whole frame.
13. BLOCK_COPY dest/src, MLA accumulator and 4th operand reads are seen.

**Checked by.**
1. 247-248, 254-255.
2. 252-275 (loop jumps, SWITCH_TABLE, asm goto), used at 1028, 1112, 1148, 1194, 1246; the vreg STORE block (1042) is gated on dls_precise_ok instead.
3. 258-262 (indexed disables the precise path), 621-641, 688-777, 828-845, 903-933.
4. 527-779 (classify per operand role, k<4 including MLA accum).
5. NOTHING for the BLOCK_COPY block (1126-1159 uses ts.end of 972-988, the next table offset; reproduced: dls-nontame-extent-ends-at-next-slot-offset.md); the STORE blocks are protected by any_nontame (996, 1042, 1161, 1210).
6. NOTHING: 972-988 takes the next table offset, which can be an interior address (&buf[8]).
7. NOTHING: 363-366/388-399 keep the seed offset through ADD/SUB of any value, 929-930 and 1246 read from it up (dls-vreg-slot-offset-below-seed.md).
8. 1003, 1049, 1091, 1133, 1179, 1225 (volatile), 313 and 48-81 (result used).
9. 837-844, 866-875, 1012-1024, 1062-1066.
10. 621-630.
11. 549-571, 897-898.
12. 769-773, 931-932.
13. 508-509, 599-602, 822-826, 795.

**Tried.**
- 3: a read through an indexed/postinc load of a never-directly-read slot: the slot is non-tame via the default arm at 764 (not run in any test: "same").
- 4: address stored at a non-base member of an escaping struct (c1.c, c2.c, d3.c, d5.c): the copy was a memcpy call and all STORE/write-call blocks are gated on any_nontame, so no hit; BLOCK_COPY never appeared there.
- 5 and 6 for the STORE blocks: any_nontame guards them; only BLOCK_COPY is unguarded (hit e1.c, e2.c).
- 1: not attacked (nested functions are known territory of other reviews).
- STORE_INDEXED/POSTINC block (1084-1123): dead code, it requires !dls_has_indexed and the store itself sets dls_has_indexed (260-262), so it never ran.
- BLOCK_COPY src/dest widths via struct lval (855-863): a3.c, b1.c, d3.c: "same", copy became memcpy.
- 7 for the memset-through-vreg block (1210-1258): a1.c, b2.c; wrong result but known_bits forwards the load first, the block is not isolated.

**Open.**  Lines 244-255 (nested-function and ijump guards), 40-81 helper dls_call_result_used and the yf noescape block (937-968, needs -fyasc-facts) were not attacked; 1161-1207 (direct write-call) only under any_nontame==0 with no hit found. The second wrong-forward of b2.c after known_bits is not identified. Most of the function ran in tests (about 370 of 702 lines), but the BLOCK_COPY and STORE-through-vreg blocks ran only in e1/e2 respectively.
- 2026-12-04 (Claude Opus 5.5): body changed (fe45a7be0f -> ea9466cf1c) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `dls_writecall_is_volatile`

- hash: a3966a327d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Returns 1 if a mem* call's PARAM0 (or, for memcpy/memmove, PARAM1) access is marked volatile, so the call is kept.

**Needs.**
  1. Volatility of a mem* copy is carried on PARAM0/PARAM1 marks (vstore).
  2. PARAM1 is an address only for memcpy/memmove names.
  3. Library-helper name lookup excludes user functions of the same name.

**Checked by.**
  1. dead_local_slot.c:37,42 (tcc_ir_access_is_volatile); vstore marks are outside this file.
  2. :41 name test.
  3. :41 ir_opt_helper_table_name returns NULL for unit functions.

**Tried.**  a1.c, a3.c (volatile memcpy dest/src, struct copy with volatile member): same; line 38 never ran (func_has_volatile_access path not reached by the programs, which only show no wrong output).

**Open.**  Whether vstore marks both PARAMs for a volatile struct member copy (not read).

## `dls_call_result_used`

- hash: bebee6b068
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Returns 1 if a FUNCCALLVAL's result is observable (lvalue/no vreg dest, or its vreg appears as any operand elsewhere), so the call is no plain write.

**Needs.**
  1. Every reader of the result vreg is an operand scanned (dest, src1, src2, 4th operand).
  2. Ops with an operand beyond these are listed.
  3. The dest itself of ci is excluded only for ci.

**Checked by.**
  1. :59-78 scans all non-NOP instructions.
  2. :73-75 covers MAC/indexed/SELECT.
  3. :67 j != ci.

**Tried.**  a1.c: `r = memcpy(loc,..); r[k]=77` result used through a pointer: same (call kept, store honored). Lines 52, 57, 63, 75, 80 not hit.

**Open.**  Other ops with a 4th operand not in the list were not enumerated.

## `dls_yf_noescape_call`

- hash: c5efde6c6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Returns the call index for a FUNCPARAMVAL/VOID whose parameter is a -fyasc-facts no-escape view, else -1.

**Needs.**
  1. The first later call with the same call id is the param's call.
  2. tcc_ir_yf_param's noescape bit is sound.
  3. Call ids are unique within the function.

**Checked by.**
  1. :96-102 scan.
  2. tcc_ir_yf_param (lifetime.c), not examined.
  3. NOTHING (assumed from IR construction).

**Tried.**  No yasc program run (lines 92-103 never ran in my programs).

**Open.**  yasc -fyasc-facts path not exercised; inlining/duplication of call ids not checked.

## `dls_temp_defs`

- hash: a7ada37f4b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Counts value defs per TEMP (saturating at 2), ignoring STORE-through-lval dests.

**Needs.**
  1. Every def of a TEMP counted, incl. non-flat ops with has_dest.
  2. Lval dests are not defs.
  3. Position < next_temporary_variable.

**Checked by.**
  1. :111-121 loop over all ops.
  2. :114.
  3. :120 bound check.

**Tried.**  a1.c h(): `p = c ? a : b` (two defs) with memset/memcpy: same. All 14 lines ran.

**Open.**  Ops writing a TEMP not via dest (e.g. calls with second result) not examined.

## `dls_vreg_frame_off`

- hash: ad9b6879db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Resolves a TEMP to an exact frame offset via a latest-def address walk requiring single-def TEMPs.

**Needs.**
  1. Every step is a single-def TEMP.
  2. The offset fits int.
  3. Walk finds the def before before_idx on the path.

**Checked by.**
  1. flags IR_AW_LATEST_DEF with def_count (:131-132).
  2. :134.
  3. ir_opt_addr_walk (alias.c) not read.

**Tried.**  a1.c, a2.c: same.

**Open.**  Known open reports dls-vreg-slot-offset-below-seed (caller/derived pointers) not mine; backward-loop redefinition not tested.

## `dls_tame_find`

- hash: 3d7ed81051
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: trivial

**Says.**  Linear lookup of a slot offset in the tame-slot table, -1 if absent.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `dls_nontame_overlaps`

- hash: f1845143dc
- status: draft
- report: dls-nontame-extent-ends-at-next-slot-offset.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  1 iff [off,off+width) intersects any non-tame slot's extent, or an unknown deref exists.

**Needs.**
  1. ts->end of a non-tame slot is the end of its frame object.
  2. width > 0 and no overflow.

**Checked by.**
  1. NOTHING: ends come from the next recorded offset (open report).
  2. caller.

**Tried.**  Known bug only.

**Open.**  nothing else

## `dls_tame_find_or_add`

- hash: e9d7a4a7cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Returns the index of the slot at off, adding it as tame with end 0.

**Needs.**
  1. cap > 0 (initialized 32).
  2. realloc results used for all three arrays.

**Checked by.**
  1. :338.
  2. :185-187.

**Tried.**  a2.c: 40 slots forced growth beyond 32: same.

**Open.**  nothing

## `dls_vr_flat`

- hash: b7ac76a7d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: trivial

**Says.**  Maps a vreg to a flat table index or -1 if out of range.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `dls_live_add`

- hash: 7bb182bf51
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Appends a live range, doubling capacity.

**Needs.**
  1. cap > 0.
  2. realloc result kept.

**Checked by.**
  1. :783 cap=64.
  2. :232.

**Tried.**  a2.c: 120+ reads, lines 231-232 not reached (reported only 7 of 9); growth untested.

**Open.**  Growth path unrun.
