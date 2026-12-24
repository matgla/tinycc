# source/opt/flat/memory/memmove_to_indexed_stores.c

## `tcc_ir_opt_memmove_to_indexed_stores`

- hash: 539765b755
- status: draft
- report: memmove-result-written-through.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces a memcpy/memmove of at most 64 constant bytes from a frame temp, whose bytes are fully set by earlier block-local stores (plus one zeroing memset), by those stores aimed at the destination (stack slot or pointer) and deletes the call.

**Needs.**
1. The call's return value (FUNCCALLVAL) is not used anywhere, in any operand position (src, dest address).
2. Size is a constant 1..64; source is the exact base of a local temp (STACKOFF or LEA/ASSIGN of one).
3. Source and destination ranges do not overlap (stack dst: range test; pointer dst: temp address not otherwise exposed).
4. The destination is a stack offset (traced through LEA/ASSIGN/ADD imm) or a pointer vreg defined before the first relocated store.
5. The contributing stores, with a zeroing memset, cover every byte of the range; later writes win and keep their order (relocated in place).
6. Each store is a plain STORE/STORE_INDEXED with fixed offset, width known, inside the range, value a vreg/imm; no VAR/PARAM named store to the temp.
7. Nothing else reads, writes or takes the address of the temp range after rewrite (the stores no longer write it); stores to the range before the first contributor are dead.
8. Between the first relocated store and the call nothing reads or writes dst (direct frame access, pointers, calls).
9. The LEA of the source has no user besides PARAM1; a named destination keeps its name; memset moves only onto a stack dst.
10. Block-local: no jump target / jump between the stores and the call.
11. Tracing a pointer dst back to its stack object (ADD/LEA/ASSIGN/STORE/LOAD chain) yields the address value, not the content of a slot.
12. No pointer into the same frame object but outside [tmp_base, tmp_base+size) can reach the range.

**Checked by.**
1. line 233-251 for src1/src2 only; dest operand (store through the result): NOTHING (bug).
2. 266-270, 275-320.
3. 344 (stackoff), 388 (traced); temp address escape: 755-776 (range only).
4. 807-808; traced 360-433.
5. 656-666, 523.
6. 559-574, 621-643.
7. 694-781 (STACKOFF operands in range only).
8. 815-870, mtis_may_touch_dst.
9. 873-912, 672-680, 925-944.
10. 290, 363, 456, 462 (is_jump_target before the NOP skip).
11. NOTHING for the LOAD step (422-431 follows a LOAD from an lval vreg as if it were the address) and the STORE step (413-421).
12. NOTHING (range test only, 770-771).

**Tried.**
- 1 dest reader: hit, out/e1.c, out/g1.c (-O1/-O2/-Os give 509, want 7709/577).
- 11 LOAD trace: out/f1-f3.c; the pointer arrives as `T***DEREF***` (lval PARAM0), rejected at line 347, so the LOAD branch was never reached: not shown, not proven.
- 12 bigger object with another pointer into it (out/a1,a2,b1,b2,c2,d2,e3.c): an earlier pass already lowered the memcpy, or the source was LEA+ADD which line 304 rejects: missed.
- Pointer dst defined after the stores (d1.c): rejected by 807, same.
- VAR / PARAM vreg as pointer dst (c1.c, a3.c): rejected at 347 / 807, same.

**Open.**
Conditions 11 and 12 not attacked successfully; the pass sees few calls because an earlier pass expands most memcpy. Lines 453-660 (memset branch 468-526), the 16-store limit, the 64-byte mask and the second (post) run at function_pipeline.c:270 ran in no program of mine. Condition 3 for a pointer dst (aliasing between dst pointer and the temp) not attacked.
- 2026-12-04 (Claude Opus 5.5): body changed (bbc2b13bb4 -> 539765b755) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `mtis_trace_stack_addr`

- hash: d34d4c938d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks back at most 8 defs of a vreg within one basic block through ADD-immediate to a LEA/ASSIGN of a local stack address; returns the LEA index and the byte offset, else -1.

**Needs.**
1. Scan stays in one block with no entry: no join, jump or hidden entry between the def found and j.
2. The def found is the reaching def of trace_vr at j (nearest earlier def, nothing in between redefines it).
3. Each ADD adds an immediate to a non-lval vreg source, and the chain reads its source at the ADD, so the earlier def of that source is the reaching one.
4. The LEA/ASSIGN source is the address of a local slot (not an lval load).
5. Offset arithmetic does not overflow or change meaning.

**Checked by.**
1. line 37 (is_jump_target break, checked before the instruction is used), line 39 (JUMP/JUMPIF/IJUMP). A jump target on the def itself is conservatively refused.
2. lines 40-42 (nearest def by dest vreg, irop_dest_defines_vreg); depth limit line 34.
3. lines 47-51: src2 imm, src1 has vreg and not lval; the backward scan continues from k-1, so the new vreg is read at k.
4. line 57.
5. caller bounds the offset against the temp range (memmove_to_indexed_stores.c: tcc_ir_opt_memmove_to_indexed_stores); int arithmetic of small immediates.

**Tried.**  p2.c (pointer arithmetic then byte and int stores into a temp copied by memcpy): same, 21 of 24 lines ran. Not tested: an ADD whose src1 is a non-lval STACKOFF operand with a vreg (line 47 accepts irop_has_vreg of a STACKOFF address; the chain would then look for a def of the VAR's vreg); I did not find a program that produces that IR.

**Open.**  Whether ADD src1 can be a non-lval STACKOFF with a VAR vreg after earlier passes (then trace_vr names the variable, not the address). The LEA path was not attacked beyond p2.

## `mtis_plain_op`

- hash: 561e2a1071
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for ops that touch memory only through their operands, 0 for everything else (calls, asm, setjmp, ...).

**Needs.**
1. Every op listed has no hidden memory read or write.
2. Unlisted ops are treated as barriers (answer 0 is safe).

**Checked by.**
1. NOTHING beyond the list itself: FUNCPARAMVAL/FUNCPARAMVOID are listed and only read their operand; reviewed by reading, the address-escape of such an operand is covered by mtis_object_addr_taken.
2. default: return 0.

**Tried.**  out/p4.c (verifier): field stores into a temp with a load / global store / pointer store between them, then memcpy to a local or a pointer: same, 4 of 6 lines ran.

**Open.**  Whether a listed op (SELECT, UMAAL, MLA) can carry an extra implicit memory operand. By reading, no.

## `mtis_object_addr_taken`

- hash: 0c1877adfe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any instruction other than the memcpy's own PARAM0 has a non-lval local STACKOFF operand whose offset falls in [lo, hi).

**Needs.**
1. Every way to take the address of the object shows up as a non-lval local STACKOFF operand in some live instruction.
2. The skipped PARAM0 of call call_id is the only use of that address by the memcpy itself.
3. The check is on the offset of the operand start, not on its extent: an operand at an offset below lo cannot reach into the object.
4. NOP instructions carry no operand.

**Checked by.**
1. lines 109-113 over all slots; an address taken before this pass and kept in a vreg is a LEA with such an operand.
2. lines 96-100 (call id and param index decode).
3. NOTHING: off >= lo && off < hi, an address of an earlier slot (e.g. the start of a larger object/array that is not the frame object boundary) is counted only if tcc_ir_frame_object_at gave lo of the whole object; correct if the object table is exact.
4. line 94.

**Tried.**  out/p4.c (verifier): memcpy to a local `dst` (h() takes `&dst.b`): same, 17 of 22 lines ran.

**Open.**  Not exercised. Needs a pointer destination plus a plain op with an lval local STACKOFF operand; I did not find one that reached it in the programs written. Depends on the exactness of tcc_ir_frame_object_at.

## `mtis_may_touch_dst`

- hash: 550ec2fa1e
- status: draft
- report: mtis-may-touch-dst-symref-indexed.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if instruction `sq` may read or write the `memcpy` destination (`[obj_lo, obj_hi)` when `dst_is_stackoff`, or any aliasing frame/global/indirect memory when destination is a pointer).

**Needs.**
1. Non-plain ops (calls, asm, branches, setjmp, etc.) return `indirect_hits` (`addr_taken` for stack dest, `1` for pointer dest).
2. All operand slots are checked, treating `base_slot` of indexed/postinc ops as a memory access even with `is_lval == 0`.
3. For `STACKOFF` operands: `is_llocal` returns `indirect_hits`, non-`addrtaken` register `VAR`/`PARAM` is skipped, address-only (`!is_lval && si != base_slot`) is skipped, `dst_is_stackoff` checks overlap with `[obj_lo, obj_hi)` (including access width and `base_slot` indexing), and `!dst_is_stackoff` checks `mtis_object_addr_taken`.
4. For `VREG` operands: `si == base_slot` or `o.is_lval` returns `indirect_hits`.
5. For `SYMREF` operands when `!dst_is_stackoff`: both `o.is_lval` and `si == base_slot` (`LOAD_INDEXED`/`STORE_INDEXED`/`LOAD_POSTINC`/`STORE_POSTINC` with `SYMREF` base) must return `1`.

**Checked by.**
1. `memmove_to_indexed_stores.c:127-129`
2. `memmove_to_indexed_stores.c:130-141`
3. `memmove_to_indexed_stores.c:144-176` (line 165 checks `off >= obj_lo && off < obj_hi` point-wise; NOTHING for wide accesses starting below `obj_lo` or `base_slot` + index reaching `[obj_lo, obj_hi)`)
4. `memmove_to_indexed_stores.c:177-188`
5. `memmove_to_indexed_stores.c:189-190` (ONLY checks `o.is_lval`; NOTHING for `si == base_slot` when `o.is_lval == 0`).

**Tried.**  `out/test_mtis_sym_idx7.c` (`hit` at `-O1`/`-O2`/`-Os`: `LOAD_INDEXED` and `STORE_INDEXED` with `GlobalSym(g_arr)` base have `o.is_lval == 0`, so `mtis_may_touch_dst` returns `0` and `memmove_to_indexed_stores` relocates stores ahead of aliasing `g_arr[idx]`; `same` with `TCC_DISABLE_PASS=memmove_to_indexed_stores`). Also `out/test_mtis_sym_idx6.c` (27/47 lines, `same`).

**Open.**  `mtis-may-touch-dst-symref-indexed.md` filed; point-wise `off` check at line 165 for `STACKOFF` `base_slot` remains by inspection.
