# source/opt/flat/memory/dead_lea_store.c

## `tcc_ir_opt_dead_lea_store_elim`

- hash: 17e7588c35
- status: draft
- report: dead-lea-store-overlapping-loops.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns into NOP every STORE to an untouched-address stack slot (direct StackLoc or through a single-def LEA temp) that no read can observe, either because a later store fully covers it in the same straight-line run or because no read of its bytes follows it.

**Needs.**
1. The function has no static chain, setjmp/longjmp, computed jumps, switch tables, inline asm, VLA, and calls only to memset/memcpy/memmove.
2. Every address of a tracked slot stays in tracked temps (single-def LEA temps); any other use of the address (escape, stored, arithmetic) disables the pass.
3. Every read of a slot byte is recorded with correct offset and width (lval source operands, MLA accumulator, memcpy source at the call position).
4. A store is kept if any read of overlapping bytes is reachable from it: later position, or earlier position reached through a loop.
5. Loop reachability: an earlier read reachable from the store through any chain of back edges, not only one loop holding both.
6. WAW: the covering store runs unconditionally after the first store, nothing reads the bytes between, and no jump target intervenes.
7. Volatile stores are kept.
8. Store and read widths (complex, 64-bit, struct) are not underestimated.

**Checked by.**
1. lines 102-122.
2. lines 124-150 (single def, exact), 328-344, 398-445 (default bails).
3. lines 196-346, 367-372 (dlea_read_width); width of complex uses `*2`, store side uses irop_complex_mul (line 469).
4. lines 532-556 for position order; the loop part is NOTHING (see 5).
5. NOTHING: lines 547-553 require one back edge (t,b) with t<=read<=b and t<=i<=b. Reported.
6. lines 483-484 (is_jump_target), 487-491, 506-516.
7. line 463.
8. lines 465-467, 498-502 (store sizes); read side 62-70. struct-typed operands fall back to 4/8 bytes: not checked further.

**Tried.**
- Two overlapping goto loops, array and struct slot (out/a1.c, out/a2.c): hit, reported.

**Open.**  Condition 8 (struct or long-double lval operands narrower than the access, complex width vs irop_complex_mul) was read, not attacked.
Condition 6 (stale is_jump_target flag) not attacked. Only about two probes ran; the review is weak beyond condition 5.

## `dlea_resolve_lval_slot`

- hash: e9717956ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and sets *slot_off when an lval operand is a bare local StackLoc or a deref of a single-def LEA temp known to hold Addr[StackLoc[off]]; else 0.

**Needs.**  1. The operand is a deref (is_lval).
2. A direct operand is a local STACKOFF with vreg -1 (no symref/frontend-temp slot).
3. A temp operand has a tracked position (p <= max_tmp) whose has_off is set, i.e. single def, exact, plain ASSIGN/LEA of a bare StackLoc.
4. The lval temp carries no extra displacement beyond the temp value.

**Checked by.**  1. line 42.
2. line 44.
3. lines 50-53, and dead_lea_store.c: the table fill (node_defs==1, !node_inexact, dq->op ASSIGN/LEA, vreg -1).
4. NOTHING in this function; lval TEMP operands carry no offset in this IR as far as read.

**Tried.**  Programs a.c, b.c (struct returns, memcpy/memset of locals, complex, long long arrays) at all levels: same.

**Open.**  Whether any lval TEMP operand can carry a nonzero offset was not checked in the operand encoder.

## `dlea_read_width`

- hash: ece5f7d568
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of a read through an lval operand: btype size, or 4/8 when the btype has no size, doubled for complex.

**Needs.**  1. The width is at least the bytes really read.
2. STRUCT/FUNC btype lvals read through here are no wider than 4 (or 8 if 64-bit).
3. Complex multiplier equals irop_complex_mul (2 on ARM) as used by the store side.

**Checked by.**  1. line 64-66 for scalar btypes.
2. NOTHING (a STRUCT-btype lval read would get width 4).
3. line 68: ARM irop_complex_mul is the constant 2 (tccir_operand.h:173), so they agree.

**Tried.**  a.c: struct returns of 8, 6, 3 bytes and union->long long; b.c: struct memcpy, complex copy. The judge shows lines 66-68 never ran, so no struct-btype read reached it; nothing broke.

**Open.**  Whether a non-STORE op ever carries a STRUCT-btype lval source of a StackLoc (would under-count width, keeping a store dead that is read). Not found.

## `is_recognized_mem_call`

- hash: 744ec04855
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the call's callee is a library memset/memcpy/memmove helper, setting *out_size_at_idx to 2; else 0.

**Needs.**  1. The callee symbol resolves to the library helper, not a user function that shares the name (ir_opt_helper_table_name returns NULL then).
2. The recognized helpers write only through param 0 and read only param 1 for size param 2 bytes.
3. A call with no resolvable symbol (indirect) returns 0.

**Checked by.**  1. purity.c: ir_opt_helper_table_name / ir_opt_sym_is_library_helper.
2. NOTHING in this function; the caller treats PARAM0 as write-only and PARAM1 as a read.
3. line 76.

**Tried.**  b.c: memcpy and memset calls on locals at all levels: same. Static user function named like a helper not tried.

**Open.**  __aeabi_memclr family is not listed (conservative: the caller then bails). out_size_at_idx is never used by the caller.
