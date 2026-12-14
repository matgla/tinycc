# source/opt/flat/memory/byte_store_merge.c

## `cmd_try_one`

- hash: f2856e6cba
- status: draft
- report: const-memcpy-stores-before-aliasing-load.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces an aligned memcpy/memmove call whose source is a fully constant-filled stack buffer by direct constant stores to the destination, and NOPs the fills, params and call.

**Needs.**
1. The call is __aeabi_memcpy4/8 or memmove4/8 with constant size 1..64 and the result dead.
2. The source is a frame buffer, every byte of [off_b, off_b+S) is written by constant stores before the call.
3. Fills and call are straight-line (no label, jump in the region), and there is no non-fill store in it.
4. The destination vreg D is a value live over the whole region (PARAM, or TEMP defined before the first fill).
5. The buffer is not read, escaped, or reached by a pointer anywhere else (no other call, no load, no store of its address).
6. The new stores to D happen where the memcpy was: no instruction that may read or write *D lies between a moved store and the call.
7. Fill values are the right constants (single-def ASSIGN #imm; last store wins per byte).
8. Width/offset arithmetic of stores and descriptors is right (partial last descriptor, widths 4/2/1).
9. The three params are found by call id and param index.

**Checked by.**
1. 642-645 (name), 648-670 (dest use), 691-696 (size)
2. 712-718, 725-760
3. 764-794
4. 699-709, 796-808
5. 810-956 (holders closure, isolation scan)
6. NOTHING for loads in the region (only stores are gated, 780-790); other writes: 780-790
7. 598-623 cmd_const_value (rse_def_map single-def), 744-752 last store wins
8. 961-973, 1010
9. 674-688

**Tried.**
6: alias load before the copy (a1.c, h_g1.c): wrong value at -O1/-O2/-Os, see the report; load after the call is safe (original order kept, stores at the call point).
6: load between fills (a2.c) same: not reached (sra/mtis rewrite first); fewer than 8 descriptors keep the stores after the load.
5: address comparison against the buffer (h_g1.c) is accepted as designed (CMP allowed).

**Open.**  The pass is reached rarely: sra and memmove_to_indexed_stores take every plain struct copy, so the programs that run it need a defeat of both (address compare). Not tried: memmove overlap with D inside the buffer, ret-value FUNCCALLVAL, 64-bit constants, TEMP D defined inside a loop, volatile fills, size/width corner cases (conditions 7, 8, 9), the holders closure with more than 128 carriers. Lines 1022-1060 (phase 5 dead-feeder removal) were not reviewed.

## `tcc_ir_opt_byte_store_merge`

- hash: 87c72c3917
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Finds runs of constant INT8/INT16 stores that together fill one 4-aligned word of one object (global symbol or
frame slot) with nothing but address arithmetic between them, rewrites the first store of the run into one INT32 store of the
combined little-endian constant and turns the others into NOPs.

**Needs.**
1. Each store of the run is a non-volatile STORE or STORE_INDEXED of 1 or 2 bytes whose value is an immediate (a plain constant, not an lvalue address).
2. The stores hit the same object and the same aligned word, follow each other from byte 0 upwards with no gap and no overlap, and a halfword sits at an even offset.
3. The (sym, offset) key is the real address: a single-def TEMP chain of ADD #imm / ASSIGN / LEA to `&sym + c` or to a frame slot without a VAR vreg; STORE_INDEXED with an immediate index and its scale; a STORE through a TEMP is an lvalue.
4. Each store lies inside its symbol (no cross-object key for symbols).
5. Nothing between the first and the last store reads or writes memory, or transfers control: only ALU ops / ASSIGN / LEA without an lvalue operand may sit between.
6. Nothing enters the run between its first and last store: no jump target, switch-table target, asm-goto label or label whose address is taken (`&&L`, `goto *p`).
7. The merged constant is right: byte order, truncation to the store width, and the result is stored as 4 bytes whichever form (STORE or STORE_INDEXED) came first.
8. Any other instruction (a store that is not a constant sub-word one, a call, a branch, a different word or object) ends the run, so an unrelated store never joins.
9. The wide store is allowed at the address: a word store to the aligned word of an object whose own alignment may be 1.
10. The merged word does not span two frame objects (the frame relayout in frame.c moves objects one by one by the offset of the operand's start).

**Checked by.**
1. byte_store_merge.c 387 (btype INT8/INT16, `irop_is_immediate`), 395 (mask), 144 (volatile, in `rse_resolve_store_addr`); a lone `irop_is_immediate` refuses an lvalue immediate: tccir_operand.c: irop_is_immediate_w.
2. 404-412 (`cur_sym == grp_sym`, `aligned_base == grp_base`, `byte_pos == grp_filled`), 418 (a run starts only at byte 0), 392 (halfword offset even).
3. 165-178 (symbol dest, `!dest.is_lval` refused for STORE at 167), 184-185 (frame slot only without vreg), 193-198 (TEMP form), 151-157 (index and scale of STORE_INDEXED), 94 (`RSE_DEF_MULTI` makes a multi-def TEMP unresolvable, alias.c: ir_opt_addr_walk refuses it), 110 (4 hops, SYMREF / TEMP_SLOT only, no VAR or PARAM base).
4. 173-174 and 201-202 (`rse_addr_escapes_sym` per store, symbol branch and TEMP branch); frame slots (sym NULL) are not bounds-checked, see 10.
5. 212-240 (`rse_is_merge_transparent`: closed list of ops; any lvalue operand refuses, 233-238), 374-375, 467-468 (everything else resets the run).
6. 374 (a NOP with `is_jump_target` is not skipped and so resets), 231 (a transparent op with the flag is not transparent), 407 (`!cur_is_jump_target` for every store but the first); the flag itself is set by compact_nops.c 182-205 (jumps and switch tables) and asm-goto marking. NOTHING for a label whose address is taken: no line looks at `func_has_label_addr` (known bug, see Tried).
7. 395, 410 (`cur_val << byte_pos*8`), 454-455 (INT32 immediate), 450-452 (dest.btype := INT32 for STORE); for STORE_INDEXED the width comes from src1 (`tcc_ir_op_set_src1` writes the INT32 immediate as given), checked by running y2/y3.
8. 465-469 (else branch), 429-463 (run closed after the merge), 355 (`i <= n` flushes the state at the end).
9. NOTHING (no line tests alignment of the symbol; unaligned `str` is legal on the target, see Tried).
10. NOTHING in this function. The only guard is elsewhere: frame.c: frame_record puts a guard byte after every frame object when optimizing, so two objects are never contiguous.

**Tried.**
- 6, label whose address is taken: known bug byte-store-merge-ignores-label-address.md; its program (out/known_label.c) judged `hit` (-O1/-O2/-Os print `0 0 0 0` for `0 6 7 8`). Not new.
- 6, switch targets: out/sw1.c (jump-table `case 0..3` fallthrough onto four byte stores, plus a switch after two stores) and out/t2.c; `same`; the run is cut at the case labels, so the table targets are flagged.
- 6, other entries: out/c1.c, c2.c, d1.c (if/else join, goto into the middle, loop header, `continue` shapes, do/while); `same`, but the merge never fired in them (lines 431-444 did not run), so they show only that the run is cut or not built.
- 9, alignment: out/al1.c compiled by hand: `g` sits at .bss+1 and the merged word is `str r1,[r3,#0]` to an odd address. Legal on ARMv8-M (no trap bit set, the object file tags unaligned access as allowed), no STRD/LDM follows it here. Not a miscompile on this target; no program judged.
- 10, two objects in one word: out/u1.c, u3.c, u4.c, u5.c dumped: arrays, shorts and chars are all laid out with a guard byte, so the stores never form a word across two objects; no merge across objects could be built.
- 1, volatile: out/t3.c, t4.c, vol1.c (volatile union member, volatile cast per store, volatile local array): `same`, lines 390-396 never ran, so line 144 stops them before the merge.
- 7, widths and signs: out/m2.c (negative `signed char`, 0x8001 and 65535 halfwords, mixed byte/halfword through a cast, odd order p[1] before p[0]) `same`; out/y2.c, y3.c, y1.c (STORE_INDEXED first in the run, union members) `same`, the word store shows in the machine code; out/m1.c (memcpy of a literal, struct initialisers, compound literals, loops) `same`.
- 3/5, aliasing writes in the run: out/z1.c (address-taken local written by ASSIGN between byte stores through a pointer): the pointer is a VAR and does not resolve, so no run is built; the walker refuses VAR bases.
- First version of out/m2.c printed `unsigned short` elements of a global array through an index and hit at -O1 up (`-32767` for `32769`, LDRSH): that is the known flat-deref-indexed-scaled-load-drops-unsigned.md and also happens with `TCC_DISABLE_PASS=byte_store_merge`. Not this function. The programs now read the bytes.

**Open.**
- No new bug found. The judge ran 28 programs; only the known label-address bug hit.
- Weak on STORE_INDEXED: it needs a resolvable TEMP base with an immediate index, and only a union/array member of a frame slot (y2, y3, t412-like) produced one before this pass. The shapes with a global base and an immediate index (disp fusion of `ADD TEMP, #imm`) all kept a VAR as the base, so line 383 and the symbol branch for STORE_INDEXED (165-178 with `is_lval` set, which line 167 does not refuse for STORE_INDEXED) were not reached with a symbol base. If a pass ever builds `sym(is_lval) STORE_INDEXED #imm`, the base would be taken for `&sym`.
- Whether the guard byte in frame_record holds in every frame object kind (struct-result temps, argument copies, VLAs, `-g` builds where it is switched off, but where the relayout is switched off too) was not read through.
- The def map is built once (rse_build_def_map); I did not check it against every earlier pass that might leave a TEMP with two defs under one position.
- `is_jump_target` correctness after the earlier flat passes (jump_thread, if_convert, loop passes retargeting jumps without compact_nops) was attacked only through source shapes, not through the passes' code.
- Not looked at: rse_collect_copy_sources (lines 286-322) beyond reading it; it only blocks a merge, it cannot make one wrong.

## `rse_resolve_store_addr`

- hash: 3ce40a2650
- status: draft
- report: alias-of-tentative-variable-is-a-new-object.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a non-volatile STORE / STORE_INDEXED, returns 1 with a (sym, byte offset) key when the destination is a global symref, a bare frame slot, or a single-def TEMP that walks back to `&sym+c` / `&slot+c`; the byte-store merge groups stores by that key.

**Needs.**
1. The op is a plain store and not volatile (a merge would change the bus accesses).
2. The key names the bytes actually written: same (sym, off) means the same memory, and the offset includes the STORE_INDEXED index and scale.
3. The width used for the bounds check is the width stored.
4. A STORE_INDEXED base that is a symref is the address of the symbol, not the value of a pointer variable held in it (is_lval is not checked on that path).
5. A direct frame slot's offset is real (no VAR-backed slot, no llocal).
6. A TEMP base is single-def and its def chain (ADD #imm / LEA / ASSIGN, 4 hops) is a pure address; the def map is the one built for this pass.
7. An access reaching outside a known-size symbol is rejected, so two objects never share a key.
8. Two Sym* for one object only lose a merge, never wrongly fuse.

**Checked by.**
1. line 140 (op), 144 (tcc_ir_instr_access_is_volatile; disp_fusion carries the marks, disp.c).
2. line 157, 172, 188, 200 (offset sums); walk alias.c:156,165,177 (acc). Weak: sym identity is the Sym*.
3. line 160-162.
4. NOTHING on the symref path (line 165-167 only tests is_lval for STORE, 195 only for the TEMP form). Not reached: STORE_INDEXED never ran here, see Open.
5. line 184-185 (!llocal, tag STACKOFF, vreg<0); walk alias.c:172-174.
6. rse_build_def_map byte_store_merge.c:53-95 (multi-def -> RSE_DEF_MULTI -> walk returns 0, alias.c:145); alias.c:149.
7. line 173, 201 via rse_addr_escapes_sym (size<=0 means unknown, accepted). The stack key (NULL sym) has no bounds check; harmless, since the merge only fuses stores that exist.
8. caller compares Sym* only (byte_store_merge.c:407); a miss loses the merge.

**Tried.**
- b1, e1, e2: global/stack byte and halfword groups, direct and via `+ const` TEMPs, negative-offset temps (e2), merge itself correct: same.
- b2, a1, a2: global pointer variable stores `g[0..3]` (is_lval sym path): same; the store went through a loaded TEMP, never the symref STORE_INDEXED.
- b3, c1, f1: volatile arrays, volatile members, volatile casts on single stores in a group, on stack, global and TEMP paths: same, volatile store breaks the group.
- c2: store of `(uchar)&x` / `(ushort)&x` into a group: not an immediate here, same.
- f3, f4: alias(gb) with group stores through both names: same (no merge across Sym*, correct).
- f2: o0 with `unsigned char gb[8];` plus alias, that is the open tentative-alias report, not this function.

**Open.**
- Lines 150-157, 161, 168 (STORE_INDEXED with immediate index) never ran in any program: disp_fusion probably makes STORE_INDEXED after this pass or only with a TEMP base and variable index, so condition 4 is unverified, attacked, not guarded.
- Line 202 (escape reject on the TEMP path) and 193-196 not reached by a valid program (reaching needs an out-of-bounds pointer).
- Stack-slot keys (sym NULL) of frontend temporaries with a negative vreg: offset trusted, no program made one.
- Weak: the code hardly ran beyond the global and local array cases; 16 programs.
