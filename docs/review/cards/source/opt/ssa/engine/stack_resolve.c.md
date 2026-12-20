# source/opt/ssa/engine/stack_resolve.c

## `ssa_opt_stack_deref_fold`

- hash: e0c7244df2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites a LOAD/STORE (or constant-index LOAD_INDEXED/STORE_INDEXED) whose address is a constant frame address into a direct StackLoc LOAD/STORE, and returns the count.

**Needs.**
1. The pointer, and every hop behind it, has exactly one definition, phi included.
2. Each hop is ASSIGN, LEA or ADD/SUB of a non-deref constant, so the value is frame address + constant.
3. The root is the address of a real stack slot: not a vreg-backed slot, a stack parameter or a deref.
4. The access really dereferences the pointer (deref operand for plain, plain base for indexed).
5. An indexed access has a constant index and scale, and the new offset is base + (index << scale).
6. The new operand has the access's width and signedness.
7. A shape the direct operand cannot express (struct, complex, indexed 64-bit) is left alone.
8. A volatile access stays volatile.
9. Alignment marks survive, so a packed access does not become a faulting LDRD.
10. The slot keeps its identity (negative temp-local vreg).
11. Later passes still see that other pointers (phi, escaped) may alias the now-direct slot.
12. The vreg's use list stays right.

**Checked by.**
1. 247, 250 (relies on use_def.c counting every writer; not read)
2. 257, 263, 269-273
3. 254-255, 304-305
4. 315
5. 328-341
6. 343, 352-353; for indexed ops, that the value/result btype is the width: gens_fusion.c (irop_indexed_load_dest) for loads, tccir_operand.c: tcc_ir_set_src1 (INT8/16 against INT32 only) for stores
7. 344, 347
8. 347 (indexed: 343 takes the base's marks)
9. 354
10. 260, 276, 311, 352
11. NOTHING
12. 369-376

**Tried.**  All "same", so attacked, not guarded (programs in out/).
- 11: phi pointer aliasing a resolved one, in and out of loops (b.c alias, loopa; e.c t3, t4).
- 11: slot address passed to a call between accesses (b.c esc; f.c d1, d2); union and byte/word mixing (b.c ch; d.c u5).
- 6: signed/unsigned char and short, unrolled and not, function pointers in an array (a.c, d.c, f.c).
- 9: packed long long, double and unsigned at odd offsets (a.c f; g.c).
- 8: volatile elements, plain and unrolled (c.c vol; d.c u3).
- 3/10: temp-local struct returns and compound literals, self-referencing pointers (e.c t1, t2); 40000-byte frame (c.c far).

**Open.**  Lines 340 and 374 never ran. For 6, the other creators of *_INDEXED (disp.c, indexed_chain.c) and later value rewrites were not audited. use_def.c's def counting (asm outputs, post-increment) was not read. x86_64 and yasc were not tried.

## `ssa_opt_resolve_lea_stackloc`

- hash: f0804b73c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial wrapper: calls the _ex resolver with no out_base_var.

**Needs.**  none beyond the types (all conditions are the callee's: ssa_opt_resolve_lea_stackloc_ex).

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  The callee's single-definition test uses def_count, not ssa_opt_def_total (a phi plus one instruction def would pass); I could not build a TEMP in that state (entry values of reassigned pointers are P-vregs, which fail the TEMP test), see p2.c.

## `ssa_opt_indirect_stack_offset`

- hash: 03afd8a5c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial wrapper: calls the _ex form with no out_base_var.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `ssa_opt_indirect_stack_offset_ex`

- hash: b264fc8c79
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the frame offset (base offset + constant index) a LOAD/STORE/LOAD_INDEXED/STORE_INDEXED through a TEMP pointer touches, or INT_MIN if not a provable constant frame address; sets *out_base_var to the VAR/PARAM vreg of the base.

**Needs.**  1. the op is the access kind for the side (else INT_MIN)
2. plain LOAD/STORE: the base is an lval deref of a TEMP vreg, not a local
3. the base TEMP resolves to a constant frame address (single def, chain of LEA/ASSIGN/ADD/SUB imm)
4. for indexed: index and scale are immediates, scale 0 (shift), so the byte offset is idx
5. the resolved address is the same on every execution of the access (single definition including phi)

**Checked by.**  1. lines 185-206 (INT_MIN for other ops)
2. lines 209-215
3. line 216 -> ssa_opt_resolve_lea_stackloc_ex (checks def_count > 1 at line 32)
4. lines 224-228
5. NOTHING for the phi part: the callee tests vi->def_count only, not ssa_opt_def_total (stack_resolve.c:32)

**Tried.**  5: loop programs where a pointer parameter is reassigned to &local after a store through it and a global store/load around it (out/p1.c, p2.c): same; the pointer is a P-vreg there, rejected by the TEMP test at line 30. out/p3.c (stack param addresses, loop-assigned local pointers, ?: pointers): same.

**Open.**  Whether a TEMP with exactly one instruction def plus a phi can arise (promoted local with no entry def); not found. Offsets of is_param STACKOFF (incoming stack args) vs locals are accepted by the _ex chain (line 49) but ssa_opt_resolve_frame_addr excludes them; not shown wrong.

## `ssa_opt_resolve_frame_addr`

- hash: 885c236fe4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks up to 16 hops of single-definition TEMP copies/ADD/SUB-imm back to a direct non-param frame address and returns 1 with the byte offset and slot vreg, else 0.

**Needs.**  1. every hop vreg is a TEMP whose total definition count (phi included) is 1
2. the root is a frame address: STACKOFF, no vreg, local, not lval/llocal/param
3. only constant immediate src2 offsets are accumulated; src2 not an lval
4. copies are non-lval, non-local vreg ASSIGNs
5. hop cap bounds the walk

**Checked by.**  1. line 250 (ssa_opt_def_total)
2. lines 254-255
3. line 270
4. lines 256, 263
5. line 246

**Tried.**  nothing NOTHING; p3.c exercised 31 of 38 lines (loop and ?: pointers) with the same result.

**Open.**  ADD src1 vs `copy`/`direct` ignores the ADD's btype (a narrowed/64-bit ADD of a pointer); not tried. Lines 264, 275-277 (SUB/ADD direct root) did not run.

## `ssa_opt_resolve_lea_stackloc_ex`

- hash: 7d18e0a966
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Follows a single-def TEMP vreg back through ASSIGN/STORE copies and ADD/SUB-immediate steps to a LEA/stack-slot address and returns the frame offset (plus the accumulated delta, and the base VAR vreg via out_base_var), or INT_MIN if it is not provably `&slot + const`.

**Needs.**
1. Every vreg on the chain is a TEMP with exactly one definition, so its value is the same at every use.
2. The chain ends at an address (LEA of a slot / non-lval STACKOFF), not at a loaded value: an lval source must not be taken as an address.
3. Each ADD/SUB step is a pure add of a constant to an address (src1 not lval, src2 a real immediate, not a symbol or other constant kind).
4. The accumulated offset is the same arithmetic as the program's (wraparound, SUB sign, INT_MIN delta).
5. ASSIGN/STORE copies on the chain do not narrow, widen or convert the value (the address survives).
6. The returned offset is the offset of the slot named by out_base_var (-1 for a direct slot, else the VAR/PARAM whose address is taken) so callers can compare slots of the same base only.
7. The loop ends (hop cap) and an exhausted cap gives INT_MIN.
8. A LEA whose src is an lval/llocal slot (which holds a pointer) is not read as the slot's own address.

**Checked by.**
1. line 33 (def_count > 1, def_instr < 0, vinfo NULL), line 30 (non-TEMP).
2. lines 49 and 55 (!is_lval); line 82 (!src1.is_lval); LEA line 39 accepts any STACKOFF or local src regardless of is_lval: NOTHING for 8.
3. line 82 uses tcc_ir_op_src2_is_imm = irop_is_immediate; whether that excludes a symbol-offset constant I did not read (see Open).
4. line 87.
5. NOTHING (no btype/size check on ASSIGN/STORE/ADD dest; relies on pointer values never being narrowed by a valid program).
6. lines 41, 51, 68 set out_base_var; callers compare it (sccp.c: sccp_lea_slot, load_cse.c: base_var ==).
7. line 29 and 97.
8. NOTHING.

**Tried.**  (judge: 5 programs, all "same", 31-40 of 54 lines ran; the STORE branch 64-74 and line 77, 97 never ran)
- 5: pointer into local int/short/char arrays via p-2, p+1, (char*)+, a[-1+1+3], overwrite and reload (a1.c f1-f5, b2.c): same.
- struct member pointers, &s.z[0]/&s.y + 2 (a2.c g1): same.
- p moved in a loop, ternary and if-selected pointers (def_count>1) (a2.c g2,g4, c1.c n1-n4): same.
- uintptr_t / long long round trip with += / -= (b1.c h3): same.
- pointer to a local pointer, &*lp, &lp[0], &(*tpp)->x with lp address-taken (need 8) (b1.c h1,h2): same, but LEA with an lval src (line 39) was not seen to run.
- &param then store/reload (b1.c h4), chain of 16 += 1 (b2.c m1): same.

**Open.**  Not run: STORE branch (lines 63-78, I do not know a source program that makes a STORE with a non-lval dest), the hop cap (line 97), the ASSIGN-from-STACKOFF direct path (49-52 in some programs). Need 3 (immediate kinds in src2) and 8 (LEA of lval) are unproven. Weak: the function ran, but the odd paths hardly did. No bug found.
