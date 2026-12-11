# source/opt/flat/memory/struct_copy_roundtrip_elim.c

## `tcc_ir_opt_memmove_global_load_fwd`

- hash: 1d0a3dbba4
- status: draft
- report: memmove-fwd-ignores-loop-reads-before-copy.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For `memcpy/memmove(local D, &global, N<=256)` whose D is only read afterwards in a straight line window, rewrites
those reads to read the global directly and NOPs the copy.

**Needs.**
1. The copy is a memcpy/memmove call with constant N in 1..256, dest a local slot, source a global address.
2. D has no reader other than the rewritten loads: no reads before the copy (loops), none outside the window, no escaped address.
3. Every address of D (LEA, ASSIGN, ADD #k) is tracked, with the right offset.
4. Each rewritten load lies inside [0, N) with a known scalar width.
5. The global is unchanged between the copy and the last rewritten load: no call, store, jump in the window.
6. No edge enters the window from elsewhere (jump target, switch table, computed goto).
7. D is not written after the copy (direct StackLoc stores, stores through addresses).
8. The operand rewritten keeps the right slot (src1/src2) and signedness.

**Checked by.**
1. 586-597 (scre_is_memcpy_like, imm N), 602 (slot), 606 (global).
2. NOTHING for reads before the copy: the scans at 661 and 778 start at ci+1. Uses after the copy: 769, 827, 693.
3. 619-641 seeds, 701-715 ADD interposer; 635/705 table overflow gives up.
4. 729, 753, 813.
5. 841-869 (calls, stores, jumps); the window is closed at last_load.
6. 839 mglf_edge_into, 844 is_jump_target.
7. 827 (direct), 769 (store through address is neither LOAD nor value-read).
8. 718-725, 890-901 (explicit if/else, signedness copied at 897).

**Tried.**
- 2: b1.c, b2.c, b4.c in out/ (read of y or *p before the copy in a loop): hit, written up.
- 2 (straight line, conditional copy over initialised y): b3.c same.
- Small structs (a1-a4.c): missed, the front end inlines the copy; no call appears.

**Open.**
Not tried: the 64-bit bitfield value-read path (749-765) and src2 forwarding; SELECT/MAC extra operand (688); the 256 limit
and MGLF_MAX overflow; switch-table edges; volatile global as source; a global that aliases D's pointer (copy from an
address-taken global written via a pointer inside the window is excluded by the no-store rule only).

## `tcc_ir_opt_struct_copy_roundtrip_elim`

- hash: eef424061d
- status: draft
- report: struct-copy-roundtrip-ignores-inline-asm-write.md, struct-copy-roundtrip-ignores-computed-goto-label.md, struct-copy-roundtrip-ignores-setjmp-reentry.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Replaces the pair `memcpy(B, A, n); memcpy(A, B, n)` (two local stack slots, constant n) by NOPs, together with the PARAM
ops of both calls, when A is unchanged between them and B is a private buffer; it returns the number of pairs removed.

**Needs.**
1. C1 and C2 are memcpy/memmove-family calls with a constant size, and each pointer argument resolves to a local frame slot
   (the resolution through a temp is right only if the temp has exactly one def).
2. C2 is the exact reverse of C1 (same two offsets, same size) and the regions A and B are disjoint and different.
3. Nothing writes A between C1 and C2: (3a) no store, (3b) no other writer of memory (inline asm output, the buffer of a
   `SETJMP`, a `BLOCK_COPY`, ...).
4. No other call lies between C1 and C2.
5. C2 is entered only from C1: (5a) no flagged jump target, switch case or asm-goto label in between, (5b) no entry the flag does
   not show (a label reached only by `goto *p`, the second return of `__builtin_setjmp`).
6. The results of both calls (the destination pointer) are dead.
7. Nothing else touches B: no read, write or address use other than the PARAMs of C1 and C2 (also not an access wider than 4 bytes
   that starts below B, and not through a frame shared with a nested function).
8. The temps that carry B's address are read only by the PARAM ops of C1 and C2.

**Checked by.**
1. 296 (`scre_is_memcpy_like`; names in util/purity.c), 300 / `scre_get_copy` 193-200, def count 155 (single def).
2. 302, 305, 352.
3a. 324-329.
3b. NOTHING (report: struct-copy-roundtrip-ignores-inline-asm-write.md; setjmp buffer and BLOCK_COPY by the same gap).
4. 317-321.
5a. 333 and 345.
5b. NOTHING (report: struct-copy-roundtrip-ignores-computed-goto-label.md and struct-copy-roundtrip-ignores-setjmp-reentry.md).
6. 356-386.
7. 393-414 with `scre_touches_region` 204-231; the 4-byte footprint (221) is doubtful for a wide access that starts below B, and
   NOTHING looks at a nested function's use of B.
8. 244-283 (`scre_is_copy_plumbing`).

**Tried.**
- 3a: stores between the copies (p5.c): `ok = 0`, no change.
- 4: `memset`/second `memcpy`/`strcpy` between (p6.c, p7.c, p8.c): the first call is not C2, no change.
- 5a: plain `goto` loop back to a label before C2 (p19.c, with a self-assign after the label that becomes a NOP), a `switch` case label
  between (p14.c), an asm-goto label (p13.c): not removed, outputs equal.
- 1/8: `p = cond ? &b1 : &b2` as an argument (p17.c, p18.c): the phi temp has two defs, rejected; the guard at 155 is hit only
  through a failed resolve (the pass line count is tiny).
- 6: the result of C1 or of C2 used after the pair (p15.c, p16.c): `dead_result` = 0, not removed.
- 7: any read of B or a second reference: none of my programs could write one that is valid and still passes line 407; the region
  gate fires on the first touching op.
- Positive control: the `retme` idiom (p1.c) is removed and gives the right value.

**Open.**
- Weak: the best program ran 60 of the 92 lines; lines 301-303 (equal offsets, overlap), 316 and 344-346 never ran.
- With named locals `struct S a, b;` (b at the lower address, -200 against -100) the pass did not fire at all (p3c.c, p3d.c,
  w16/w30/w40.c); with `struct S b, a;` it does.  The op that fails the `b_ok` scan there was not found (no debug build, and
  `make` is not allowed): an unexplained missed optimisation, or a hidden condition.
- Condition 7: an access wider than 4 bytes that starts below B would escape the footprint; B's address must be a plain
  `Addr[StackLoc]` (no ADD is followed, line 125-), and I found no valid program where such an access exists.  A nested function
  that reads B through the static chain was not tried (clang rejects nested functions, so the judge cannot give a verdict).
- Not tried: volatile A or B (the copies are observable accesses), `__builtin_apply`, `NL_SETJMP`.
- No retry of `-O0` against `-Os` beyond what the judge does; programs judged: about 26.

## `scre_counts_as_def`

- hash: 69ebc6f825
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the dest vreg when q is an instruction that defines a vreg (not NOP, not STORE_INDEXED, dest vreg >= 0 and irop_dest_defines_vreg); 0 otherwise.

**Needs.**  1. A store through a pointer (dest is an lval of the vreg) is not counted as a def.
2. Every real def of the vreg is counted (an undercount would let a multi-def temp look single-def).
3. The same predicate is used when building the table and when asking about dq in scre_resolve_slot_addr, so both sides agree.

**Checked by.**  1. irop_dest_defines_vreg(od) (line 72) and the STORE_INDEXED exclusion (line 68).
2. Line 68-72; ops without dest are skipped by has_dest. NOTHING for STORE_POSTINC's updated pointer (dest/src1 of the write-back is not looked at: it is a redefinition of the pointer vreg that is not counted when the op has no dest vreg).
3. scre_def_count line 107 and scre_resolve_slot_addr line 155 both call this function.

**Tried.**  Param/STORE shapes (out/p1.c, p2.c): a PARAM redefined by `p = &a` is lowered as `P0 <-- T [STORE]`, counted as a def, and rejected by the LEA/ASSIGN op test; a store through a param is `T***DEREF*** <-- x [STORE]` through a copy temp, never an ASSIGN with an lval dest, so the 'count 0, dq not counted, dq is ASSIGN' path of scre_resolve_slot_addr (dq a store-through of a def-less vreg) was not reachable. p3.c f4 (two-def pointer) stays correct.

**Open.**  STORE_POSTINC/LOAD_POSTINC write-back redefinition: these ops appear only after the backend, not before this pass; not run.

## `scre_def_slot`

- hash: 771fa6f2d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Open-addressing probe: returns the slot holding vr, or the first empty (key -1) slot.

**Needs.**  1. Table has at least one empty slot (else the loop never ends).
2. vr >= 0 (negative keys are the empty marker).
3. Table is built (mask >= 0, arrays non-NULL).

**Checked by.**  1. scre_def_count line 98: size >= 2*n, so at most n entries fill under half.
2. Callers: scre_def_count line 109 uses dv >= 0 (line 72); line 115 is called from scre_resolve_slot_addr with vr >= 0 (line 136).
3. scre_def_count line 94 builds it before line 115.

**Tried.**  n/a: sizing argument above; p1-p5 all ran it (5 of 5 lines) without a hang.

**Open.**  Hash is `(uint32_t)vr * c` masked; no overflow issue. Nothing open.

## `scre_defs_invalidate`

- hash: 852b9560e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the def-count table and marks it not built.

**Needs.**  1. The table is rebuilt (or not used) after every IR change that could add a def.
2. No dangling use of key/cnt after the call.

**Checked by.**  1. Called at pass entry (line 291), after each rewrite (line ~418) and at exit. A rewrite only NOPs calls, which removes defs, so a stale table could only overcount (conservative); the invalidation after the rewrite is not needed for soundness. Other passes sharing this static are not an issue: it is invalidated at entry and exit.
2. mask = -1 forces rebuild; tcc_free(NULL) is fine at first call.

**Tried.**  n/a (trivial)

**Open.**  nothing

## `scre_def_count`

- hash: e8ed13b51c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the number of instructions counted as defining vr, building the whole-function table on first use.

**Needs.**  1. The count covers every instruction of the current IR (index < next_instruction_index) and the table is not stale upward-wrong (undercount).
2. Allocation sized for n (2n slots rounded to power of two, min 16).
3. A vreg that is defined implicitly (PARAM at entry) has no instruction def: the count is 0 for it.

**Checked by.**  1. Loop lines 104-113 over all n; invalidated after each rewrite (line 418).
2. Lines 97-99.
3. NOTHING: the count says 0 for a def-less vreg, so `count > counts(dq)` cannot reject by itself; the caller needs dq to be a def. In scre_resolve_slot_addr that holds because dq must be LEA/ASSIGN with a non-lval dest.

**Tried.**  Param-reassign (p1.c): `if (c) p = &a;` gives a STORE def on P0 which is rejected by the op test; no way found to give the param an LEA/ASSIGN def while keeping the incoming value.

**Open.**  A def-less vreg whose textually latest 'dest' is an ASSIGN/LEA with lval dest (a store through the pointer written as ASSIGN) would be accepted (count 0 > 0 is false). The front end emits STORE for those, so no program was found.

## `scre_resolve_slot_addr`

- hash: 852a2095c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resolves a call-param operand to a stack slot offset and locality: a direct non-lval StackLoc, or a vreg whose only def, textually before the call, is LEA/ASSIGN of a non-lval StackLoc.

**Needs.**  1. The operand really is the address of that slot at the call (single reaching def).
2. The vreg has no other def anywhere (phi of a ternary, loop redefinition).
3. The def is an address-of (no src2, no lval) and is_local reported correctly.
4. The def textually before the use dominates it (single-def temp or VAR).

**Checked by.**  1/2. Line 155: scre_def_count(vr) > scre_counts_as_def(dq) rejects any second def.
3. Lines 157-163.
4. NOTHING explicit: for a vreg with exactly one def this holds for temps; a PARAM-typed vreg gets its redefinition as a STORE (op test line 157). A single-def VAR read on a path that skips the def is UB in C.

**Tried.**  p1.c (`if (c) p = &a;` then memcpy(p, &b)): same, the def is a STORE, rejected. p2.c (`*pp = &a` before the copy): the store-through goes via a temp copy, P0 has no def, rejected. p3.c f4 (pointer with two defs): same. p5.c ternary/pointer sources: same.

**Open.**  No-def vreg whose latest dest-mention is an ASSIGN with lval dest (see scre_def_count). Dominance of the single def by the use was not tested with a goto into the middle.

## `scre_is_memcpy_like`

- hash: 3eea1195d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when q is a call whose callee is a library helper named memcpy/memmove (incl. aeabi and __tcc_memmove).

**Needs.**  1. A user function of the unit named memcpy is not treated as the helper.
2. The helper semantics are exactly copy of N bytes from src to dst (non-overlapping or memmove-safe), returning dst.

**Checked by.**  1. ir_opt_helper_table_name returns NULL for a function of this unit (purity.c:105).
2. Name table in purity.c:28.

**Tried.**  n/a: predicate; a wrong 'yes' needs a differently-behaving function that is a library helper with that name.

**Open.**  Callee reached through a pointer or via an alias symbol of memcpy is not tested; 'no' is safe.

## `scre_get_copy`

- hash: fed84ecbe5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Extracts dst slot, src slot and constant size of the memcpy at call_idx; 1 only when both are local stack slots and size > 0.

**Needs.**  1. Params 0-2 belong to this call.
2. Size is an immediate; both addresses are local slots.
3. Returned size positive.

**Checked by.**  1. ir_opt_get_call_param_operand (util/call_params.c).
2. Lines 193-198 (dl, sl).
3. Line 200.

**Tried.**  p3.c: runs lines 185-191, 193, 195, 197, 199-200 with real copies; not-local and non-immediate size paths (`memcpy(&b, p, n)` with a variable) skipped.

**Open.**  Size larger than the actual slot object is not checked here; the rewrite only removes the copies, so only the region [off, off+size) matters.

## `scre_touches_region`

- hash: e72a85c113
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when any local StackLoc operand of q lies in (or within 4 bytes before the end of) [lo, lo+sz); is_write set only for an lval dest of a STORE variant.

**Needs.**  1. Every instruction that reads, writes or takes the address of a byte of B is reported.
2. Operands in the 4th slot (SLOT3: scale, accumulator, SELECT cond) are inspected too.
3. An access wider than 4 bytes that starts before lo and overlaps B is reported.

**Checked by.**  1. Lines 212-221 for dest/src1/src2 StackLoc operands; an address of B copied into a temp is reported at the LEA/ASSIGN itself.
2. NOTHING: the 4th operand is not scanned. It can only be a vreg, scale or immediate in the pre-SSA IR (a StackLoc there would need a MLA accumulator or SELECT condition that is a frame address), so no program.
3. Footprint check is `off + 4 > lo`: a 64-bit access at lo-4 would be missed, but it would have to be an access to another object overlapping B, which needs UB.

**Tried.**  p3.c f1-f3: direct loads of B (f3 `b.x[1]`) and an address-of B in a VAR (f2) were reported and the pair kept; `same`. 2: not run.

**Open.**  SLOT3 operand being a StackLoc; ops with a 64-bit access ending inside B.

## `scre_call_id`

- hash: 35e5f39516
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes the call id from a FUNCPARAM/CALL instruction's src2 immediate.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `scre_is_copy_plumbing`

- hash: bc6c98c4e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Given an instruction k that touches B, true when it is a FUNCPARAM of C1/C2, or a non-lval LEA/ASSIGN of a StackLoc into a TEMP that only FUNCPARAMs of C1/C2 use.

**Needs.**  1. A FUNCPARAM of C1/C2 touching B is the dst/src param of those copies (and no third param).
2. A TEMP holding &B is not read, stored through or redefined anywhere but C1/C2 params.
3. Call ids identify exactly the two calls (not reused by a duplicated call).
4. A non-TEMP vreg holding &B is refused.

**Checked by.**  1. Lines 247-250.
2. Scan 262-281 including 'dest is dv' as a use (line 272).
3. NOTHING: ids come from the front end; loop unrolling or inlining copies of the same call could duplicate an id.
4. Line 260.

**Tried.**  p3.c f2 (B's address in a VAR) and f3 (direct B load) rejected the elimination; plain f1 accepted. Duplicate call ids: not reached (a pair surviving unrolling needs both copies after C1/C2 adjacent).

**Open.**  Duplicated call ids after inlining/unrolling not tested. Known reports (inline asm, setjmp, computed goto) concern the caller's window, not this function.

## `mglf_btype_width`

- hash: 80c392c44b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of a scalar base type, 0 for anything else.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  p6.c (verification: `struct T y = g;` then constant-offset field reads) ran 5 of 9 lines (int/short/char widths): same.

**Open.**  nothing

## `mglf_resolve_global_src`

- hash: 35bc04235c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resolves a memmove src param to a non-lval global symref: directly, or through the textually latest LEA/ASSIGN def of a vreg.

**Needs.**  1. The operand is the address of that global at the call (single reaching def).
2. The vreg has no other def (as scre_resolve_slot_addr requires: a ternary `c ? g1 : g2` has one LEA per arm).
3. Def is a non-lval, non-local symref with no src2.

**Checked by.**  1. Latest-def scan (489-507).
2. NOTHING: unlike scre_resolve_slot_addr there is no scre_def_count check; the latest textual def is taken.
3. Lines 498-504.

**Tried.**  p5.c (`struct T y = c ? g1 : g2;` and `p = c ? &g1 : &g2; y = *p`): same; lines 505-508 never ran, i.e. the lowering did not produce the LEA def shape (the phi temp failed line 498/503), so the missing check was not reached. p4.c: direct symref path.

**Open.**  Condition 2 is missing; a program where the phi temp is `T <-- LEA g1` / `T <-- LEA g2` before memmove(y, T, N) and y only loaded would hit it, but the ternary lowerings tried gave other shapes. Not proven.

## `mglf_is_value_read_op`

- hash: 6cd5a8a1c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops whose lval source operands are plain value loads (ALU ops, shifts, CMP, bitfield extract, ASSIGN).

**Needs.**  1. For every listed op an is_lval src operand reads exactly its btype width at that address.
2. Ops that are not listed (LEA, stores, calls, FP) are refused.

**Checked by.**  1. By construction of the whitelist, with the caller checking width via mglf_btype_width and offset range (line 728 for LOAD).
2. default: 0.

**Tried.**  p4.c reached it (4 of 6 lines): ALU deref reads of the copied struct stayed correct.

**Open.**  Whether CMP/SHL with an lval at src2 and a differing operand width needs the caller's extra check is a caller question.

## `mglf_edge_into`

- hash: 478e48f44f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an IJUMP exists, or any JUMP/JUMPIF/switch-table target lies in (lo, hi].

**Needs.**  1. Every way of entering the window is covered: jumps, switch default and entries, computed goto, asm goto, setjmp return.
2. Jump targets are instruction indices of the current IR.

**Checked by.**  1. IJUMP, JUMP, JUMPIF, switch tables handled (lines 544-560). NOTHING for asm goto labels (func_has_asm_goto) and SETJMP re-entry; those are the known cause of the open reports for this file, not tested again.
2. Callers use it right after tcc_ir_op_dest_imm.

**Tried.**  p4.c h3 (switch after the copy) did not run this function (the copy was not in the shape needed). p6.c (verification: k1 straight-line field reads after `y = g`, k2 with an `if` inside the load window) ran 9 of 18 lines (not the switch-table path 553-562, nor 545 IJUMP): same at every level.

**Open.**  asm goto into the window; setjmp. Reports listed on the card for the file cover the sibling pass, not this function.

## `mglf_extra_operand`

- hash: 356975b956
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the 4th pool operand for MAC ops, LOAD_INDEXED, STORE_INDEXED and SELECT.

**Needs.**  1. Every op with a fourth pool operand is listed.
2. The operand exists in the pool.

**Checked by.**  1. NOTHING against ir_op_has(op, IROP_A_SLOT3) (op_props.c): the list is hand-written; LOAD/STORE_POSTINC carry a fourth operand too (irverify.c:72). They appear only after the backend, not before this pass.
2. Pool position follows the op's shape.

**Tried.**  p4.c ran all 6 lines; no program found with a postinc op at this stage.

**Open.**  Using ir_op_has(op, IROP_A_SLOT3) would make the list follow the table.
