# source/opt/flat/memory/mem_inline.c

## `mi_try_expand`

- hash: a991c3eef3
- status: draft
- report: mem-inline-narrow-store-into-register-local.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces a call to memcpy/memset/__aeabi_mem{cpy,set,clr}* with constant small size by 1..n LOAD/STORE (or
LOAD_INDEXED/STORE_INDEXED) quads, recycling the call's PARAM/CALL slots or inserting quads; returns 1 if it rewrote.

**Needs.**
1. Arguments are constant sizes/values in the expected position per kind (memset: dst,val,n; aeabi memset: dst,n,val; clr: dst,n).
2. Size and piece counts are within limits; value of memset nonzero only up to MEMSET_MAX.
3. Base operands are plain vregs/symrefs/stack addresses (not lvals, not llocal, not constants).
4. The call result is unused (memcpy returns dst).
5. A direct-slot (STACKOFF) access is a single offset-0 piece.
6. A direct access to a LEA-resolved VAR vreg writes/reads exactly the whole variable (piece width == variable size).
7. All loads/stores happen after every instruction feeding the arguments (slots after last foreign instruction, or insert at call).
8. Unaligned bases are not paired into LDRD/STRD (UNDERALIGN), unless the aeabi 4/8 variant.
9. The LEA temp has a single def, so the resolved slot is the one the temp points to.
10. memcpy byte order: loads of a group happen before its stores; distinct src/dst (overlap is UB).
11. memset immediate pattern replicated by width; value masked to 8 bits.

**Checked by.**
1. 364, 388, 396, 404 (has/plain_imm per kind), 410.
2. 368, 370-383, 392, 400, 407, 414, 422-429.
3. 384, 417 via mi_base_ok (lines 80-106).
4. 419 via mi_result_used.
5. 435, 439, 450 (np == 1 for resolved LEA), 435 for np>1 stack cases.
6. NOTHING (r == 1 at 447-448 and 458-459; width never compared with the variable).
7. 484-503 (foreign instruction scan), 514-520 (insert).
8. 532-535, 568-569, 588-589, 614-615.
9. mi_resolve_lea_base 124-142 (counts defs of the vreg).
10. 548-594 (ld,ld,st,st order); overlap itself not checked (UB).
11. 598-603.

**Tried.**
- 6: memcpy/memset of 1 or 2 bytes into an unsigned/int/short local whose address is only taken by the call: wrong at -O1/-O2/-Os, so reported (b1.c, b2.c, c2.c). Not the case with 4-byte pieces nor with stack-slot (STACKOFF) locals such as arrays, structs, float/double/long long locals (a1.c passes f3..f4, f7..f12).
- 5, 7, 11: struct/array locals, 8-byte memset/memcpy into stack objects, loops, pointer params (a2.c; the program itself is unclean because of host disagreement on g10 overflowed buffer/strlen, so it proves nothing).
- 6 for src: 1/2-byte reads from an int/float VAR (c2.c h1, h2, h3) read the low bytes correctly, "same".
- 7: redefinition of an argument vreg between PARAM and call needs unsequenced writes (UB): not tried.

**Open.**
- Not tried: the local_copy (nn 5..8) path with `insert`, aeabi4/8 variants reached only from the frontend, `mi_x86_expand_memcpy` (x86 only).
- Why memset(&x, 0xff, 1) gives the right value (h9) while memset 0 does not: probably the zero-extended immediate coincides; not examined.
- 6 for src with nn larger than the variable is UB only; not tried.

## `mi_x86_expand_memcpy`

- hash: 062cc3fe40
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites a memcpy call with a constant length 0..32 and vreg or symbol pointers into 8/4/2/1-byte indexed loads, then the matching stores, plus `result = dst` if the result is used.

**Needs.**
1. The callee is the library memcpy (builtin expansion allowed).
2. The length is a constant in 0..32, and the pieces cover exactly that many bytes within the arrays.
3. Each base is a value or symbol whose address is usable by an indexed access (no abstract stack slot).
4. An is_lval base holds a pointer-width value, so widening the read to INT64 reads only that object.
5. A pointer read from memory is read once, before any store of the copy can change it.
6. Argument operands still have the same values at the call, where the accesses are inserted.
7. All source bytes are read before any destination byte is written (or the copy does not overlap).
8. Jumps that reached the argument setup or the call still execute the inserted copy.
9. If anything uses the result, it receives the original dst value.
10. The new temps have the width of their piece (64-bit ones marked as such).
11. Volatile accesses made by evaluating the arguments are kept, also for n == 0.
12. TLS, extern and symbol+addend bases are addressed correctly by the indexed ops.

**Checked by.**
1. mem_inline.c: tcc_ir_opt_mem_inline (no_builtin_funcs test, mi_classify by name)
2. 269, 272, 290-297
3. 272, mi_x86_base_ok 256-262
4. NOTHING (the front end's integer-to-pointer conversion produces a temp, so 313 only sees pointer lvals in what was tried)
5. 307-315
6. 283-288
7. 318-333
8. NOTHING (283-288 does not look at jump targets; relies on a jump entering at the first PARAM, never at the CALL, since tcc_ir_insert_instructions_before moves a target on the CALL past the inserted code)
9. 300, 335-336 (mi_result_used; no test that dst itself is unchanged by the stores)
10. 320-325, 330
11. NOTHING for src when n == 0 (307 skips the load)
12. NOTHING (left to the backend)

**Tried.**
- 4: `(char*)` of 32-bit and 64-bit globals, struct member, param, volatile deref (d.c, e.c): same; 309-315 did not run for the 32-bit one.
- 8: switch with fallthrough and goto, do/while with the call at the loop head, calls in conditional loops (c.c, f.c): same.
- 9: `p = &p; r = memcpy(p, &x, sizeof p)` local and static, store through the result, result into global or address-taken local, result chained in a loop (a.c, f.c): same.
- 11: not run; the dropped read of a `volatile` pointer would not show in program output.
- 12: `__thread` array and pointer, extern array, symbol+offset, string literal (b.c): same.
- Also double/int globals read around a copy, overlap-free copies within one array, ternary arguments, register pressure with 31-byte copies (c.c, f.c): same.

**Open.**  PIC/GOT and weak symbol bases not run (judge builds -fno-pic). Condition 11 was not confirmed in the emitted code. No miscompile found; "same" proves none of the NOTHING conditions.

## `mi_classify`

- hash: 0b6181cacf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a helper name to a memcpy/memset/memclr kind and sets *aligned4 for the aeabi 4/8 variants.

**Needs.**  none beyond the types

**Checked by.**  trivial lookup, no condition (NULL name and library-helper filter are done by the caller via ir_opt_helper_table_name).

**Tried.**  a1/a2/a3/a4 ran memcpy and memset names (12 of 22 lines).

**Open.**  memset/aeabi variants not run.

## `mi_base_ok`

- hash: a65fdc84ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts a non-lval vreg/symref/direct stack-slot address as a base; flags stack slots.

**Needs.**  1. base is a value pointer, not a loaded one (is_lval rejected, l.92). 2. stack slots are not llocal (l.100). 3. vreg >= 0 (l.95).

**Checked by.**  1: l.92; 2: l.100; 3: l.95. The STACKOFF+vreg rewrite (l.85-90) depends on irop_is_vreg_value.

**Tried.**  a2-a4 (lines 92-105 partly run).

**Open.**  Lines 87-90 and 98-105 never reached.

## `mi_resolve_lea_base`

- hash: df94db8592
- status: draft
- report: mem-inline-narrow-store-into-register-local.md, mem-inline-narrow-load-from-register-local.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 2 with a STACKOFF address, 1 with a VAR slot operand when the base is a single-def TEMP `LEA T <- &V`, else 0.

**Needs.**  1. single def of T (l.136-141). 2. def is LEA of a non-llocal slot (l.148-152). 3. result r==1 may be used only when the access covers the whole variable. 4. offset-0 single piece (caller l.439/450).

**Checked by.**  1: l.138. 2: l.148,151. 3: NOTHING, for the destination (known report) nor for the source (mem-inline-narrow-load-from-register-local.md). 4: caller np == 1.

**Tried.**  a2.c (hit at -O1/-O2/-Os, right with TCC_DISABLE_PASS=mem_inline): `memcpy(&c, &y, 1)` / `memcpy(&h, &y, 2)` from a register-promoted int `y` into an exactly-as-wide char/short copies all 32 bits of y (source side: mem-inline-narrow-load-from-register-local.md, IR `T3 <-- V1 [LOAD]; V0 <-- T3 [STORE]`); h2's `memset(&z, 0, 1)` into an int is the known destination-side report.

**Open.**  nothing beyond the two reports.

## `mi_btype`

- hash: 5716fcaf05
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Width 4/2/else 1 to the INT32/INT16/INT8 btype.

**Needs.**  none beyond the types

**Checked by.**  caller passes 1, 2 or 4 (mi_pieces).

**Tried.**  none

**Open.**  nothing

## `mi_pieces`

- hash: 58358e5353
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Splits n bytes into 4/2/1 pieces with offsets; returns the count or -1 if more than MI_MAX_PIECES are needed.

**Needs.**  1. offsets and widths sum to n. 2. -1 when the cap is hit.

**Checked by.**  1: l.181-187. 2: l.188.

**Tried.**  a1-a4 ran all lines.

**Open.**  nothing

## `mi_emit_at`

- hash: ff61c88a30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Writes a quad at an existing slot or inserts a fresh one before it with dest, src1, src2 and a trailing imm operand in the pool.

**Needs.**  1. operand pool order dest,src1,src2,accum. 2. insert path gives a quad that tcc_ir_insert_instruction_before copies. 3. slot is valid.

**Checked by.**  1: l.204-207. 2: l.209. 3: callers.

**Tried.**  insert path (197-199, 209) never ran in my programs.

**Open.**  Insert path not exercised (local_copy / small_clear with too few slots).

## `mi_result_used`

- hash: c8b3b05c1d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the FUNCCALLVAL result vreg is read by any other instruction (src1, src2, accum or an lval dest).

**Needs.**  1. every use kind covered. 2. a later reuse of the same vreg as a plain def is not a use.

**Checked by.**  1: l.228-241. 2: def with non-lval dest does not match.

**Tried.**  Only the early path ran (l.218-222: result unused).

**Open.**  The scanning lines 223-243 never ran; a program using memcpy's return value would exercise them.

## `mi_x86_base_ok`

- hash: 705ca76752
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  x86_64 only: accepts vreg or symref bases, lval ones to be loaded once.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Rework (claude-opus-5-5, 2026-12-10): out/rw_x86_memcpy.c, judged in the x86_64 mode (review_pipeline.py eval --func source/opt/flat/memory/mem_inline.c:mi_x86_base_ok alone: review_reach.x86_only is true for it, the pack's ARM judge is not), memcpy of 13/32/7/0/24 bytes with a vreg base (parameters, returned result used), symref bases (two globals), an lval base (`memcpy(d, gp, 7)`, gp a global pointer), a zero length and a stack-array source: same at every level, 6 of 6 lines ran.

**Open.**  nothing

## `tcc_ir_opt_mem_inline`

- hash: 885aefc6dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks the calls; classifies library-helper calls and expands them via mi_try_expand (x86_64: mi_x86_expand_memcpy first).

**Needs.**  1. the callee is the library helper, not a user function (ir_opt_helper_table_name). 2. pass disabled by flags.

**Checked by.**  1: l.647. 2: l.631-634.

**Tried.**  a1-a4 exercised the loop.

**Open.**  nothing
