# source/ir/frame.c

## `frame_lifetimes`

- hash: e7f259a416
- status: draft
- report: ret-temp-argument-not-escaped.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Computes, for every live frame segment, a lifetime hull (source order and RPO) from the references of the object and of
the vregs that carry its address, escapes objects whose address leaves the function's tracked flow (to end of function or inlined
scope), refines loop-carried ones by byte-level liveness, widens the rest over loops, and records copy candidates; returns 0 if the
CFG or a vreg id cannot be followed.

**Needs.**
1. Every vreg that can hold a frame address gets that object as taint, or the object escapes (ops outside passes_value/keeps_pointers escape; two objects meeting in a vreg escape).
2. A pointer put in memory, returned, or given to a callee that may keep it escapes the object; an escaped object is live to the function end or its scope end.
3. Objects exempt at a call (nocapture callees, sret pointer, ARG_COPY, RET_TEMP) really cannot be kept past the call; results derived from them are tracked.
4. The CFG (all jump, switch and fall-through edges) is complete; unknown shapes return 0.
5. Any path from a later reference to an earlier one crosses a back edge whose span the widening reaches, in both orders (fixpoint).
6. A block-scoped object is not widened over a loop that leaves or re-enters its block, so scope start/end must be current after every pass that moves code.
7. Every read of an object has a USE event; a KILL/WRITE event is a real unconditional write of known bytes (width, rel from a def-once pointer).
8. vseg/vrel: a pointer with one definition has that one place; every definition (dest) is counted.
9. Pointer-valued ops with a memory destination do not hide a pointer store.
10. Events and refs cover every operand slot (dest, src1, src2, slot3) of every op, and FUNCPARAMVAL is read at its call.

**Checked by.**
1. frame.c 2442-2503 (taint fixpoint), 2653-2664 (default: escape), frame_taint_merge 887-896 (MULTI escapes both).
2. 2631-2638 STORE/STORE_INDEXED/POSTINC; 2667-2673 address-taken VARs; 2682-2694 end of escaped ranges.
3. 2648 for ARG_COPY and RET_TEMP: NOT guarded (report). nocapture/sret: 2647-2648 and frame_callee_nocapture by callee name; result flow 2468-2481.
4. frame_rpo 1117-1300 (switch tables, JUMP/JUMPIF, RETURN leaders); returns 0 at 2410. Computed goto, setjmp: the caller (tcc_ir_frame_relayout), not read.
5. 2699-2727 loop widening fixpoint (reasoned: the chain of overlapping back-edge spans).
6. 2718 reads scope_start/end; kept current by passes only through tcc_ir_frame_scope_* (known bug: switch-head-leaves-frame-scopes.md).
7. frame_ev_operand 1399-1455, frame_precise_lifetimes 1472-1620 (rmask from all USEs, cover only for size <= 64).
8. 2520-2530 counts dest definitions only; the POSTINC base advance is not counted, but those ops are made after relayout (regalloc_post.c:1853).
9. NOTHING: a passes_value op (ASSIGN, ADD ...) with a memory destination joins no taint and escapes nothing (2465-2467 skips non-VAL dest); STORE is the only op the frontend and passes make, not shown to be the only one.
10. 2447-2449 (operand count), 2624-2625.

**Tried.**
- 3: a RET_TEMP's address passed to a callee that keeps it, an array written in between: HIT (out/r1.c, r2.c), report written.
- 3: strchr/memcpy/strcpy results carrying an address past a later local (out/b1.c, b2.c, b5.c): same (the nocapture result join, line 2479, ran only in b2).
- 5, 7: array written partly per iteration, read whole, next to a second array in the loop; volatile, memset and memcpy forms (out/c1.c .. c4.c): same.
- 7, 8: pointers `&a[1]`, `&b[2]` kept in locals with writes at negative and positive offsets (c2.c): same, but lines 2559-2570 (vseg) did not run: the pointers were folded into direct frame operands.
- 5: loop whose body compares the addresses of two objects written every iteration (b4.c): same (both hulls contain the CMP).
- 9: not attacked: no source shape found that leaves a pointer-valued ASSIGN/ADD with a memory destination.

**Open.**
- Weak: the vseg/vrel path (2531-2571) and the memcpy/memset write events (2602-2616) hardly ran; no attempt to make a kill from them wrong.
- Scope starts/ends after code-moving passes other than switch_head (jump_thread, abort_tail_merge, dup_diamond, loop_bottom_test) were not tried.
- Whether the caller really skips computed goto, asm goto and returns-twice before frame_colour was not read.
- Why `strcpy(c, z)` left c escaped in out/b2.c (esc=1) was not looked at: an unrelated precision loss or a hole in nocapture.

## `frame_rpo`

- hash: d405d2ace6
- status: draft
- report: frame-rpo-ignores-asm-goto-edges.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Splits the instructions into basic blocks, numbers them in reverse post-order of the CFG (unreachable blocks last, source order), and returns the RPO position of each instruction, the back edges in RPO and in source order, and the CFG (blocks, successors, post order); returns 0 on an invalid switch table.

**Needs.**
1. Every control-flow edge of the function is a successor edge (JUMP, JUMPIF, SWITCH_TABLE, fall-through, asm goto, computed goto, longjmp/second return of setjmp).
2. Every jump target starts a block (leaders), and every terminator ends one.
3. Fall-through exists exactly when the block's last op can continue to the next instruction (conservative extra edges are safe).
4. Switch table id and its targets are in range before they are read (both passes).
5. Successor array is big enough (nb*2+4 start, growth by extra+1).
6. n >= 1 (stack[0], next_succ[0] with nb = 0 would overflow).
7. Non-back edges go forward in the positions; back edges are reported both ways (position and source index).
8. Cleanup frees everything exactly once on every exit (early goto done and ok path).

**Checked by.**
1. NOTHING for asm goto (report); IJUMP, label addresses, setjmp: frame.c ~3228 (`func_has_label_addr`, `tcc_ir_calls_returns_twice`, ijump scan) in the relayout caller.
2. Lines 1128-1155.
3. Lines 1176-1177 (non-fall ops listed; others fall).
4. Lines 1141-1143 (first pass validates tid; second uses same ops). Targets are range-checked (1136, 1148, 1201, 1210).
5. Lines 1178-1183.
6. NOTHING in frame_rpo; caller frame_lifetimes allocates with `n > 0 ? n : 1` so n == 0 is contemplated, but frame_rpo would write stack[0] into a 0-size malloc. Not reproduced (a function always has a return).
7. Lines 1247-1285 (DFS RPO property; dst <= src).
8. Lines 1297-1315 (ownership moved to cfg, rest freed).

**Tried.**
- 6: not tried, no function without instructions can be built from C.
- asm goto: see report (hit).

**Open.**  n == 0. Irreducible and huge switch graphs ran only in thought. Only one program ran the function (1 file); the function is otherwise "attacked, not guarded" on loops, switches and unreachable blocks, which I did not vary.

## `tcc_ir_frame_relayout`

- hash: f9d74b670f
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites+reports

**Says.**  It lays the frame out again -- dropping the objects no operand names, giving objects whose lifetimes do not
overlap the same bytes, packing what is left towards the top -- rewrites every stack operand by its segment's
displacement, raises `*ploc` to the new frame bottom and returns how far the bottom moved (0 when no layout is kept).

**Needs.**

1. It runs once per function, and only where the frame is reachable through IR operands alone: no debug info, no bounds
   checking, not variadic, no static chain, no captured or nested function, no VLA or setjmp instruction.
2. No operand names a frame byte below `bottom`: such an offset is in no segment, so it is neither held in place nor
   rewritten, while the bottom may still rise past it.
3. The segments tile `[bottom, 0)` with no hole and no overlap, so every operand offset in that range resolves to
   exactly one segment.
4. Every operand naming a frame byte is rewritten by its segment's displacement.
5. No operand that must keep its offset -- a parameter's slot, a vreg-backed StackLoc -- names a byte of a segment that
   moves.
6. Nothing outside the operand pool names a frame byte: the SValues inline asm saved, the gaps (parameter homes,
   `__label__` and setjmp buffers), the spill slots the caller adds afterwards.
7. A struct operand's new offset stays inside the `int16` its `aux_data` holds.
8. Only the layout that is kept has its merged copies deleted, and a deleted copy is the whole of what is deleted.
9. The two objects of a deleted copy really get the same bytes.
10. The new bottom is at or below every offset that stays in the frame.
11. Consecutive live segments move as one block, so an address computed across them stays valid.
12. A pinned segment -- a gap, an inline-asm reference, an attempt-1 struct pin -- never moves, whatever is merged or
    packed around it.
13. An address one past the end of an object still names that object.

**Checked by.**

1. 3181, through `frame_function_eligible` (714-736); the caller gates on `optimize > 0` and the pass switch
   (regalloc_entry.c:3602).
2. 3179 and 3194-3195, and the caller: `compute_min_stack_ref` (backend/generators/regalloc.c:473) raises `loc` to the
   lowest STACKOFF offset and the lowest inline-asm reference. It counts `IROP_TAG_STACKOFF` only, while
   `frame_operand_concrete` (653-662) also takes a VREG-tagged operand with `is_local`/`is_llocal` and no vreg:
   NOTHING for that shape.
3. 3187 (sort by start), 3096-3144 (`frame_build_segments`), 634-648 (`frame_seg_find`).
4. 3276-3290.
5. 655 for a parameter's slot. For the vreg-backed StackLoc: NOTHING but the comment at 650-652, which claims
   `machine_op_from_ir` resolves it against the vreg's own offset.
6. 3166-3171 (inline asm) and 3112-3141 (gaps); the spills are the caller's, after the pass
   (regalloc_entry.c:3604-3618). NOTHING for a frame byte named only by another pass's side table.
7. 3250-3261 (the second attempt pins what a struct operand names), 3281-3286 (`tcc_error`).
8. 3211-3213 (the previous attempt's list is freed first), 3263-3273.
9. 2964-3011 and 3062-3076 (`frame_colour`); 1801 and 2277 refuse a copy whose object is pinned or escaped.
10. 3293-3297, with 2833-2839 (`frame_place`) and 744-771 (`frame_pack_runs_ex`).
11. 754-768.
12. 2836-2838, 760-764, and 1801/2277 refusing a copy with a pinned object.
13. NOTHING in this function; `frame_record`'s guard byte (frame.c:62-90) is what keeps such an address inside its own
    record. Known bug, reproduced: docs/bugs/frame-relayout-drops-array-named-by-its-end.md.

**Tried.**

- 4, 5, 9, 12 and 13 with five hits that are not this function's: out/b2_memcpy_name.c, out/b2_keeps_pointer.c,
  out/b4_strlen_keeps.c, out/b4_memcmp_keeps.c (a user function named memcpy, strlen or memcmp is taken for the library
  helper) and out/b3_known_onepastend.c (the known one-past-the-end bug, want 4321, got 1 at -O1/-O2/-Os). The first
  four print the same wrong values with `TCC_DISABLE_PASS=frame_relayout`. Report:
  library-helper-name-matches-user-function.md.
- 9 with out/b2_memmove_name.c, also a hit (want 1207, got 407): `TCC_FRAME_DBG` gives its two objects different
  units 64 bytes apart and the last IR still holds the call and reads the destination's own slots, so no layout or
  deleted copy of this function explains it. The pass-disable check could not be re-run: the judge's `libtcc1` build
  failed on a read-only tree. Not attributed.
- 5 with out/b4_vreg_stackoff.c: same, and the IR holds no operand with both a vreg and a stack offset.
- 6 and 11 with out/b5_packing_computed_goto.c and out/b3_asm_goto.c: same; the packing path 3237-3248 ran and was
  right, a pointer into the packed run included.
- 7 with out/b4_bigstruct_bigframe.c and out/b6_big200k.c: same; a struct operand was rewritten (3281-3286) and the
  fits test 3252-3258 ran, the new offset stayed in range.
- 8 and 9 with out/b5_real_memcpy.c: same; the merged word copies were NOP'd (3266-3269) and the result is right.
- 8 with out/b2_inline_two_calls.c: same; inlining gives each inlined call a fresh call id, so
  `ir_opt_nop_call_params` cannot reach another call's parameters.
- out/b5_word_copy.c: missed, 4 of 72 lines (the struct was scalarised, no frame object was left).
- out/b1_memcpy_name.c (hit, but the program itself has a signed overflow) and out/b1_memmove_name.c (unclean, same
  overflow): first variants, replaced by the out/b2_* programs.

**Open.**

- 3217-3225 (the second attempt's pinning) and 3194-3195 (measuring the frame from the lowest object) never ran in any
  of the 18 programs: no struct operand naming a frame slot ever landed below -32768 -- the ones produced name cold
  objects that colouring keeps near the top -- and `frame_objs[0] < bottom` never held.
- The lifetime machinery the layout rests on (frame.c 1117-2380: `frame_rpo`, `frame_precise_lifetimes`,
  `frame_find_word_copies`, `frame_objs_apart`) was read only where the copies and the pinned/escaped rules are
  decided. The known `asm goto` hole (frame-rpo-ignores-asm-goto-edges) was attacked once, out/b3_asm_goto.c, and did
  not reproduce with that shape.
- 2: no program produced a VREG-tagged local operand without a vreg, so the mismatch between `frame_operand_concrete`
  and `compute_min_stack_ref` is unread, not cleared.
- 5: `machine_op_from_ir` was not read; the comment at 650-652 is the only evidence that a vreg-backed StackLoc does
  not name a moved byte.
- The three hits of report case 2 (a callee that keeps a pointer) still fail with eight passes disabled, and case 3 is
  not attributed: the pass behind them is not identified.
- frame_dfe.c, lifetime.c and regalloc.c were not reviewed; they are outside this function.
- 2026-12-04 (Claude Opus 5.5): `library-helper-name-matches-user-function.md` closed: fixed by cece2109f6; its test bug_libc_name_own_function.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `frame_colour`

- hash: 71e6423cf6
- status: draft
- report: none
- by: Claude Sonnet 5.5 (medium), 2026-12-04
- kind: fact

**Says.**  Gives every movable frame object a new offset below the lowest pinned one, so that objects whose lifetimes are disjoint share bytes (`seg[s].delta`), first merging the two objects of a recorded copy (memmove call or word load/store run) into one unit; it returns the new frame bottom, or 1 when that layout is not kept, and hands back the copies it merged so the caller can delete them.

**Needs.**
1. Every instruction that reads or writes an object's bytes (directly, through a traced pointer vreg, or as a call argument) is attributed to it, and every pointer that is not traced marks the object escaped.
2. The control-flow graph holds every edge, so each lifetime covers all points where the object may be read later (loop back edges, liveness, both orders).
3. An escaped object is live from its first reference to the end of the function (or of its inlined body or block).
4. Two units get overlapping bytes only if their lifetimes are disjoint in at least one of the two orders.
5. Placement: every moved unit lies below the lowest pinned unit, aligned as before, as big as the biggest object in its group.
6. Call copy `memmove(D, S, len)`: S's last reference is the call, D's first is the call or the definition of its pointer, neither is escaped or pinned, len <= both sizes; the whole group hulls are re-checked at each merge.
7. Word copy: the loads and stores sit in one block, and S and D behave the same as one object as they do as two (symbolic run); the other objects the run touches are in neither group.
8. The merged object sits at the same offset modulo the weaker alignment, so the other object lands exactly on the kept start.
9. A merged copy is deleted only if its layout is kept (placed >= packed), and then every merged one is, and nothing else.
10. A segment left out of every unit (never referenced by an instruction) is not read or written by any executed code, for it keeps its old offset while others are moved over it.
11. Nothing reaches the frame except through IR operands: no setjmp, computed goto, `asm goto`, VLA, nested function, variadic frame, -g, bounds checking; inline-asm frame references are pinned.
12. After the second attempt no STRUCT operand names an offset below -32768 (its offset field is 16 bits).

**Checked by.**
1. frame.c 2575-2672 frame_lifetimes (every operand of every instruction: frame_use 2593, escapes 2631-2665, VAR/PARAM address taken 2667-2673); pointer flow 2456-2503. Whether the list of ops that pass a pointer on (frame_op_passes_value 938-993) is complete: NOTHING that checks it, I found no op missing.
2. frame_rpo 1117-1321 (jump, jumpif, switch table; fallthrough also after TRAP/LONGJMP, only extra edges); widening 2699-2727; liveness 1472-1653; frame_colour 2947 gives up when it fails. `asm goto` edges: NOTHING (known bug frame-rpo-ignores-asm-goto-edges.md). Computed goto: left out by relayout 3228-3235.
3. frame.c 2682-2694.
4. frame_place 2807-2808 (overlap needs both orders to overlap), frame_colour 3019-3031 (hull of both orders, merged hulls 3002-3008).
5. frame_place 2796-2798, 2819, 2827, 2833-2839; frame_colour 3024-3025, 3000-3001.
6. frame_colour 2971-2973 (group hulls), frame_find_copies 1795-1818 (pinned/escaped/len, last use at the call, first use at the pointer's definition with nothing between touching D).
7. frame_colour 2978-2994, frame_find_word_copies 2254-2371, frame_word_copy_try 2196-2214, frame_word_copy_sound 1876-1941, frame_groups_apart 2874-2890.
8. frame_colour 2995-2998.
9. frame_colour 3060-3076 and frame.c 3263-3273 (attempt reset 3211-3213). A call id used by two calls: ir_opt_nop_call_params (call_params.c 89-113) NOPs the params of every earlier call with that id: NOTHING in frame_colour or frame_lifetimes ensures ids are unique.
10. frame_colour 3019 leaves out only segments with no instruction reference (first > last); frame_lifetimes 2575-2593 scans all instruction operands. Operands a pass left in the pool but no instruction uses are never run.
11. frame_function_eligible 715-735, tcc_ir_asm_frame_ref 687-712 and frame_build_segments 3164-3171 (asm pins), relayout 3228-3235. `asm goto`: NOTHING (known bug above).
12. frame.c 3209-3262 (second attempt pins every object a STRUCT operand names) and the error at 3283; frame_colour itself has no check.

**Tried.**  34 programs through DIR/judge, all "same" or unclean/o0 (not a miscompile); the `out/` directory holds them.
- 1 (pointer ops): a1-a4, c1-c4, p1, p2, q1-q3: word and call copies, structs with a pointer (`p = &s`) read after the copy, D escaped before or after the copy, S reread through memcmp or a field, copies in loops and switch, 3-way swaps, odd sizes (5, 7, 3 bytes, a struct with padding), arrays with variable index in blocks and loops; strchr result pointing into a local buffer (out/q2.c).
- 2: loops with back edges that jump out of and into block-scoped arrays, `goto` into a block (out/e3.c, q1.c); statement expressions and compound literals (out/e2.c f only; its g differs at -O0 already: o0, not looked at).
- 4, 5, 6, 7, 8: b1, b2, f4 (merges ran: word copies in b1/b2/c3, call copies in f4 with lines 2995-3010 and 3071-3072 run); the S-written-again-after-the-copy and D-modified shapes (out/h1.c, h2.c, not judged: no merge happened).
- 9: while-loop headers with a copy in them (out/r1c.c, r2c.c) that the optimiser might duplicate with the same call id: no merge happened, so nothing shown.
- 12: frames of 40 KB and 33 KB with struct copies on both sides of the big array (out/d1.c, d2.c): same.
- Random generator out/gen.py (8 files r1-r14): the optimiser forwarded every copy, no merge ran: the files prove nothing about the merge code.
The merge code (2978-3010) ran in few programs and only in the simple shapes, so this is weak: most "same" verdicts say the layout and the lifetimes were right, not the copy merging under pressure.

**Open.**
- Merging was reached only for a chain of at most 3 copies, never with a precise (liveness) word copy whose D is escaped (frame_word_copy_ordered 2134-2191), never with TAINT_MULTI touches (2986-2988), never with the second attempt (3211-3226, frames over 32 KB with a pinned STRUCT object that has to stay).
- Not reviewed line by line: scope handling (tcc_ir_frame_scope_* 180-420, scope widening condition 2714-2718) for passes that move instructions without renumbering; frame_dfe.c; frame_build_segments 3091-3139 (overlap merge of records, scope merge 3128-3129).
- Known bugs in this area, not re-tried: frame-rpo-ignores-asm-goto-edges, ret-temp-argument-not-escaped (the kind test at 2648), switch-head-leaves-frame-scopes, frame-relayout-drops-array-named-by-its-end.
- A call id shared by two calls (code duplicated by a pass) would make a merged copy NOP the params of another call (condition 9): I could not make a pass duplicate a call.
- Unit size is the object's size without the guard byte, so a one-past-end pointer of an object can equal the start of another one after colouring (only visible by comparing the pointers).
- out/e2.c g (compound literals in a ternary, `&(T){..}` in a loop) differs at -O0 against the hosts: not investigated, not this function.

## `frame_find_word_copies`

- hash: 30afcd3f8e
- status: draft
- report: word-copy-run-misses-call-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  It records, for frame_colour, runs of LOAD S / STORE D word moves after which S and D may share bytes and the moves be deleted.

**Needs.**
1. The moved temp is defined once, by that LOAD, and used only by that STORE.
2. LOAD and STORE are in one block, in that order.
3. Source and destination are the same offset in two different objects, same width, inside both.
4. The width used is the number of bytes the move really copies.
5. Neither access is volatile; neither object is pinned; S's address does not escape.
6. Outside the run S and D never hold live values at once.
7. Every read or write of S or D inside the run is seen, including those made by a call.
8. Inside the run, reads see the same bytes and D ends with the same bytes when merged.
9. Nothing reaches an escaped D or S through an unknown pointer inside the run.
10. Other objects the run touches are not in the same colour group.

**Checked by.**
1. 2242-2248, 2266.
2. 2270.
3. 2273, 2276-2278.
4. 2276 `frame_btype_width`: ignores `is_complex`. NOTHING for a complex-typed move (none was produced).
5. 2277, 2280.
6. 2309/2330 -> frame_word_copy_try 2206-2212.
7. NOTHING for a call whose argument was pushed before the run (report). Line 1900 covers only an escaped D.
8. frame_word_copy_sound 1895-1938, subject to 4 and 7.
9. 2277 (S), 1900 and frame_word_copy_ordered (D); frame_taint_merge escapes both targets of a two-way pointer.
10. 2347-2370, frame_colour.

**Tried.**
- 4: out/c1.c (`d = s; __imag__ s = c`): same; the IR splits the copy into two 4-byte moves.
- 4: out/c2.c (complex array copy with an imag write between): same; split too.
- 4: out/c3.c (complex via by-value parameter): same; split, little of the function ran.
- 7: out/m1.c (memset argument before a two-word copy): missed; the copy was forwarded away.
- 7: out/m2.c, m3.c, m4.c: hit at -O1.

**Open.**  9 and 10 were read, not attacked. 6 rests on frame_lifetimes' events, which also use `frame_btype_width`
(see 4); they were not reviewed. A call between two moves of one run (not widened) was not run separately.
frame_colour's skip of a second copy of an already merged pair (`rd == rs`) was reasoned about only.

## `frame_precise_lifetimes`

- hash: 48b04862d3
- status: draft
- report: frame-complex-read-counts-half-the-bytes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.** For each non-escaped, unpinned object that touches a loop and is killed somewhere, it replaces the lifetime by
the hull (source order and RPO) of its references and the blocks where backward liveness has it live, and marks it
`precise` so the caller does not widen it over loops.

**Needs.**

1. Every read of a candidate is a USE event on that object.
2. A USE's offset and width cover all the bytes it reads (they build `rmask` and `gen`).
3. A WRITE's offset and width name only bytes that are definitely overwritten.
4. A pointer's recorded offset (`vrel`) is its value at every use.
5. A call's WRITE (sret, memcpy/memset) happens after the call's reads of the object.
6. The CFG has every control-flow edge.
7. A kill needs every byte that is ever read to be overwritten before any read in the block.
8. Events in unreachable blocks do not shorten a lifetime.
9. The hull covers every point where the object is live or written, in both orders.
10. An escaped object is never narrowed.

**Checked by.**

1. frame.c: frame_ev_operand and the event loop of the caller; RET_TEMP escape is open report ret-temp-argument-not-escaped.md
2. NOTHING for complex operands (frame_btype_width, line 1375): report. Unknown width or offset: line 1528
3. frame.c: frame_ev_operand (rel < 0 or w <= 0 makes a USE); the memcpy size must be an immediate
4. frame.c: caller (one definition, not PARAM, address not taken). Asm operands escape the object through the default case of the escape switch (by reading). Post-increment fusion is in regalloc_post.c, taken from reading to run after relayout
5. line 1507 with frame_ev_cmp (USE first)
6. frame.c: tcc_ir_frame_relayout skips colouring on IJUMP and label addresses; asm goto is open report frame-rpo-ignores-asm-goto-edges.md
7. lines 1555, 1566-1575
8. lines 1544-1547
9. lines 1626-1636, plus frame_use in the caller for references
10. line 1487

**Tried.** No NOTHING without a report. Doubtful ones attacked, not guarded:

- s1.c (memmove inside one buffer, struct copy, memset of a middle range, partial memset at the loop end): same.
- s2.c (struct passed by value and returned into itself, writes split over branches): same.
- c2.c, c3.c, c4.c (float, double, short complex copied to another complex): same.

**Open.** Lines 1503-1504 (word cap) and 1546-1547 (unreachable block) never ran. Condition 4 got no program: p1.c was
invalid (it read an uninitialized value) and was not redone. The post-increment ordering was not checked in a dump.
Other widths that depend on `is_complex` outside this function (word copies, `frame_obj_live`) were not reviewed.

## `frame_operand_concrete`

- hash: 115ee9423a
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 and writes the frame offset into `*off` when the operand is a concrete stack slot (no vreg, not a parameter, tagged STACKOFF or VREG with is_local/is_llocal); returns 0 otherwise.

**Needs.**  1. The operand is not IROP_NONE.
2. The operand has no vreg (vreg < 0).
3. The operand is not marked is_param.
4. The operand's tag is IROP_TAG_STACKOFF, or is IROP_TAG_VREG with is_local or is_llocal.

**Checked by.**  1. L655
2. L655
3. L655
4. L658

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c all ran all 8 lines; verdict same.

**Open.**  nothing.

## `frame_operand_offset`

- hash: 6a0e029dd4
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 when frame_operand_concrete succeeds and the resulting offset lies in [bottom, 0); writes the offset into `*off`.

**Needs.**  1. frame_operand_concrete's conditions (see its card).
2. `bottom` is the frame bottom (≤ 0), so that [bottom, 0) is the valid frame range.

**Checked by.**  1. L666 (calls frame_operand_concrete)
2. NOTHING

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran both lines; verdict same. The caller guarantee for condition 2 comes from the relayout driver which sets `bottom = *ploc` from the frame layout.

**Open.**  nothing.

## `tcc_ir_frame_range_referenced`

- hash: 85fb2ad7ce
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any operand in the IR pool or any inline-asm frame reference names a byte of the frame range [off, off+size); returns 0 otherwise.

**Needs.**  1. `ir` is non-null.
2. `size` > 0.

**Checked by.**  1. L676
2. L676

**Tried.**  No program ran this function (all verdicts list it under "did not run"). The caller `tcc_ir_frame_range_referenced` is called from `source/obj/tccdbg.c:3037` only when debug info is being emitted and the frame object has a frontend offset; no program produced that shape.

**Open.**  nothing.

## `tcc_ir_asm_frame_ref`

- hash: 672c912685
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 and writes the frame offset of the k-th inline-asm operand that names a concrete frontend frame slot (VT_LOCAL/VT_LLOCAL, vr == -1, not a parameter); returns 0 when no such operand exists.

**Needs.**  1. CONFIG_TCC_ASM is defined.
2. `ir` is non-null.
3. The SValue's value kind is VT_LOCAL or VT_LLOCAL.
4. The SValue has no vreg (vr == -1).
5. The SValue is not marked VT_PARAM.

**Checked by.**  1. L689 (#ifdef)
2. L690
3. L699
4. L699
5. L699

**Tried.**  r1_1.c, r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r2_4.c, r2_5.c, r2_6.c, r1_2.c, r1_6.c ran the scan lines (690-700) but never reached the success path (701-704); verdict same. No program produced an inline-asm operand that satisfied conditions 3-5 simultaneously.

**Open.**  nothing.

## `frame_function_eligible`

- hash: 5fb66eb81c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the function is safe to relayout: no debug/bounds-checking mode, no variadic/static-chain/captured/nested functions, and no VLA/SETJMP/NL_SETJMP instructions.

**Needs.**  1. `tcc_state->do_debug` is false and bounds checking is off.
2. The function is not variadic, has no static chain, no captured variables, no nested functions.
3. No instruction in the function is VLA_ALLOC, VLA_SP_SAVE, VLA_SP_RESTORE, SETJMP, or NL_SETJMP.

**Checked by.**  1. L716
2. L718
3. L722-735

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran 8 of 12 lines (the pass-through path); rejection lines 717-719, 726, 731 never ran; verdict same. No program produced a function that triggered any rejection condition.

**Open.**  nothing.

## `frame_pack_runs_ex`

- hash: 44e1abfbcb
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Computes the new frame bottom after packing consecutive live segments into runs (optionally writing deltas when `write` is true); a run containing a pinned segment does not move.

**Needs.**  1. Segments are sorted by start address (ascending).
2. `nseg` is the correct count.
3. Each segment's `live`, `pinned`, `start`, `end` fields are set correctly.

**Checked by.**  1. NOTHING
2. NOTHING
3. NOTHING

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c, r1_6.c ran 17-19 of 20 lines; verdict same. The caller `frame.c: frame_lifetimes` guarantees conditions 1-3 by building segments from sorted frame objects.

**Open.**  nothing.

## `frame_pack_runs`

- hash: 6a0339f0d2
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Calls frame_pack_runs_ex with write=1, applying deltas to segments and returning the new bottom.

**Needs.**  1. frame_pack_runs_ex's conditions (see its card).

**Checked by.**  1. NOTHING

**Tried.**  No program ran this function (all verdicts list it under "did not run"). The caller `frame.c: frame_lifetimes` at line 3248 invokes it only after the eligibility and segment-building steps succeed; no program reached that point.

**Open.**  nothing.

## `frame_classify`

- hash: be3aa5675d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Classifies one IR operand as none, a frame-slot memory access (MEM), a frame-slot address (ADDR), a vreg value or dereference (VAL/DEREF), or the address of a stack-resident variable (VAR_ADDR), and gives the frame segment or vreg id it names. It sets `fl->bad` for a vreg outside the taint tables.

**Needs.**
1. A no-vreg operand is reported as a frame slot only if it is a concrete stack-relative operand (not an immediate, symbol or param) and its offset lies in [bottom, 0).
2. That offset lies inside a known segment (binary search over sorted, disjoint segments).
3. MEM versus ADDR is decided by is_lval or llocal only.
4. A vreg of type 1..3 and position inside the taint table, otherwise `bad` is set and NONE returned.
5. For a vreg operand the tag and flags map to the right access kind (VREG lval = DEREF, VREG = VAL, STACKOFF llocal = DEREF, STACKOFF lval = VAL, STACKOFF = VAR_ADDR).
6. The callers check the access width against the segment (`classify` does not).

**Checked by.**
1. frame.c: frame_operand_concrete 655-659
2. frame.c: frame_seg_find 636-647 (the sort and disjointness of fl->seg come from the builder, not read)
3. 855 (only the flags; the operand's btype is not looked at)
4. 858-860
5. NOTHING for the llocal case under a VREG tag (a spilled-vreg operand takes VAL/DEREF by the lval flag alone); 865-871 for the others
6. frame.c: frame_op_slot at 1862-1868 (checks width); other callers (1717, 2263, 2356) not read

**Tried.**
- Address-taken arrays and struct members, pointer-to-end, `p[-1]`, memcpy'd structs, sibling-scope locals (a1, a2, a3, b2): same, 14-15 of 22 lines.
- Address-taken scalars and params passed to a callee, pointer-to-pointer, loops (b1, b3): same, 17 of 22 lines, so VAL and VAR_ADDR ran.
- Byte aliasing through casts in loops (a4): same.

**Open.**  Line 847 (none operand) ran only in a2.c; lines 860-861 (`bad`), 870 (STACKOFF llocal) and 873 (other tag with a vreg) never ran. Condition 5's llocal case and the segment-table ordering were not tested. 7 programs, no bug found; the weak point is that the code hardly ran beyond the common paths. I did not read the earlier card.

## `frame_taint_ref`

- hash: 343e444713
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns a pointer to the taint array entry for a given vreg (indexed by type and position decoded from the vreg id).

**Needs.**  1. The vreg's type is in [1,3] and position is within taint_size[type] (bounds-safe indexing).

**Checked by.**  1. `frame.c: frame_classify` (L858 checks bounds before calling)

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran both lines; verdict same.

**Open.**  nothing.

## `frame_escape`

- hash: d41627ccd8
- status: draft
- report: ret-temp-argument-not-escaped.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks frame segment `t` as escaped (`fl->seg[t].escaped = 1`) when `t >= 0`.

**Needs.**  none beyond the types (`t < fl->nseg`, ensured by callers `frame_classify` and `frame_taint_merge`; callers decide which references escape, with open report `ret-temp-argument-not-escaped.md` in `frame_lifetimes`).

**Checked by.**  `frame.c:883-884` (`if (t >= 0) fl->seg[t].escaped = 1;`).

**Tried.**  —

**Open.**  Nothing in `frame_escape` itself; `frame_lifetimes:2648` misses escaping `FRAME_OBJ_RET_TEMP` passed as a non-sret argument (`ret-temp-argument-not-escaped.md`).

## `frame_taint_merge`

- hash: 3c47edee02
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Merges two taint values: returns the non-NONE one if one is NONE, returns the common value if equal, otherwise escapes both segments and returns TAINT_MULTI.

**Needs.**  1. `a` and `b` are valid taint values (TAINT_NONE, a segment id, or TAINT_MULTI).

**Checked by.**  1. NOTHING

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran 3-5 of 8 lines; the escape path (893-895) never ran; verdict same. No program produced two different non-NONE taint values to merge.

**Open.**  nothing.

## `frame_taint_join`

- hash: 0f92516716
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Joins taint value `t` into the taint entry of vreg `vr`; marks `fl->changed` if the entry changed.

**Needs.**  1. `vr` is a valid vreg with type in [1,3] and position within taint_size (guaranteed by caller).

**Checked by.**  1. `frame.c: frame_lifetimes` (the taint-join loop iterates only over valid vregs)

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran all 7 lines; verdict same.

**Open.**  nothing.

## `frame_op_taint`

- hash: c31746cf61
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the segment id that a value operand points into (via its address or its taint), or TAINT_NONE.

**Needs.**  1. frame_classify returns FOP_ADDR or FOP_VAL for the operand.

**Checked by.**  1. L912-916 (the function itself dispatches on the classify result)

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran all 7 lines; verdict same.

**Open.**  nothing.

## `frame_use`

- hash: 75936c1193
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Updates the first/last instruction index and RPO position of segment `s` to include instruction `i` at position `p`.

**Needs.**  1. `s >= 0` (checked inline).

**Checked by.**  1. L923

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran all 12 lines; verdict same.

**Open.**  nothing.

## `frame_op_passes_value`

- hash: fa7d39a6a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 for the IR ops whose result is computed from their source values, so a frame address among the sources may be (or be derived from) the result. It is used by frame_op_keeps_pointers, the ref-event classification and the taint fixpoint.

**Needs.**
1. Every op that has a dest and can carry a source pointer's bits into it is in the list: arithmetic, logic, shifts and rotates, moves, select, bitfield ops, pack and zext, byte and bit reversal, multiply-accumulate forms.
2. Ops that are not in the list either cannot carry a pointer into the result (float, compare, load from memory) or are handled by another branch (LOAD, FUNCCALLVAL, STORE) or make the pointer escape.
3. For the multiply-accumulate ops the accumulator is joined too (the caller reads src1, src2 and the accum).
4. The list agrees with irop_config (a listed op has the dest and sources the taint code reads).

**Checked by.**
1. frame.c:942-988 (every integer ALU op in tccir.h is named; NEG, NOT and SXT do not exist as ops, they are SUB, XOR and ASSIGN).
2. frame.c:1000-1014 (the keep-pointers list has the rest); frame.c:2467-2492 (LOAD, FUNCCALLVAL); every other op reaches `default: return 0`, so the pointer escapes, which is the safe side.
3. NOTHING in this function: it is the caller's job at frame.c:2499 (tcc_ir_op_is_mac). Not read.
4. NOTHING (not checked).

**Tried.**
- 3: u4/v1/v3/v4 (out/): a local array's address through and/or/shift/bswap twice/select, read after a block-local array is reused. Same, 6 of 6 lines ran.
- 2: w1/w2 (out/): the address through `asm` output (ASM_OUTPUT is not in the list). Same: it escapes.
- 1: w3/w4 (out/): ternary with `p+1`, `p--` and a byte offset by `k-k`. Same.
- A first batch (t1, t3, u1-u3, v2) was invalid (a pointer truncated to 32 bits, a use after scope, a misaligned pointer; judge: unclean) and proves nothing.
- t2 (out/): `o0` (hosts 39, tcc -O0 34; -O1/-O2/-Os 39). Not this function: its `id()` is `c ? (b ? x : x) : x`, whose inner SELECT of two equal frame-slot loads loses the second load of the ITE at -O0 (`ite eq; ldreq r0,[sp,#8]; strne r0,[sp,#4]`), known bug select-equal-slot-arms-drops-second-it-load.md.

**Open.**  The programs never ran SMULxy, UMAAL, UMULL, PACK64 or REV64 with a pointer. Those ops are written late (ra:smulxy), after the frame pass, or need 64-bit pointers. The accumulator join (needs 3) and irop_config consistency (needs 4) were not checked. Weak: the function is a 56-line table, and my programs only reached its default and ALU cases.

## `frame_op_keeps_pointers`

- hash: 8ca424bdc3
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 for IR ops that read their sources without letting a pointer among them escape (includes all frame_op_passes_value ops plus CMP, TEST_ZERO, JUMP, JUMPIF, LOAD variants, BLOCK_COPY, SWITCH_TABLE, SWITCH_LOAD, PREFETCH, NOP).

**Needs.**  1. `op` is a valid TccIrOp enum value.

**Checked by.**  1. NOTHING

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran 6-8 of 8 lines; verdict same.

**Open.**  nothing.

## `frame_op_has_slot3`

- hash: 90bf4c46b2
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the given IR op has a fourth operand slot (IROP_A_SLOT3), delegating to ir_op_has.

**Needs.**  1. `op` is a valid TccIrOp enum value (< TCCIR_OP_COUNT).

**Checked by.**  1. NOTHING

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran both lines; verdict same.

**Open.**  nothing.

## `frame_call_id`

- hash: 5dcef5dd81
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Decodes and returns the call ID from an encoded operand (extracts imm64 then applies TCCIR_DECODE_CALL_ID).

**Needs.**  1. The operand encodes a valid call ID in its imm64 field.

**Checked by.**  1. NOTHING

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c, r1_6.c ran both lines; verdict same.

**Open.**  nothing.

## `frame_callee_nocapture`

- hash: 0de3410c18
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 for C library functions that keep no pointer argument past the call, 2 when the result may point into the first argument, 0 otherwise.

**Needs.**  1. The callee operand is IROP_TAG_SYMREF.
2. The symbol resolves to a library helper (not a same-named function of the current unit).
3. The helper name matches one in the keeps_none or returns_arg0 tables.

**Checked by.**  1. L1045
2. L1048-1049
3. L1051-1056

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c ran 7-11 of 15 lines; the name-match paths (1051-1057) never ran; verdict same. No program called a recognized library helper through this path.

**Open.**  nothing.

## `frame_cfg_free`

- hash: d7a310a08a
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Frees all arrays in a FrameCFG struct and zeroes it.

**Needs.**  1. `cfg` was previously allocated by frame_cfg_build (pointers are valid or NULL).

**Checked by.**  1. `frame.c: frame_lifetimes` (the caller builds then frees the CFG)

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r2_3.c, r1_1.c, r1_2.c, r1_6.c ran all 9 lines; verdict same.

**Open.**  nothing.

## `frame_callee_arg0_size_index`

- hash: bad214cedc
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the argument index holding the byte count for memcpy/memmove/memset-family library calls (2 or 1), or -1 if the callee is not such a function.

**Needs.**  1. The callee operand is IROP_TAG_SYMREF.
2. The symbol resolves to a library helper.
3. The helper name matches one in the size2 or size1 tables.

**Checked by.**  1. L1095
2. L1098-1099
3. L1101-1106

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c ran 7-11 of 15 lines; the name-match paths (1101-1107) never ran; verdict same.

**Open.**  nothing.

## `frame_ev_add`

- hash: 639a0f0ac7
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Appends a FrameEv record to the events array, growing the array when full; does nothing when `s < 0` or `i < 0`.

**Needs.**  1. `s >= 0` and `i >= 0` (checked inline).

**Checked by.**  1. L1364

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c ran 6 of 7 lines; the early-return line 1365 never ran (callers always passed valid indices); verdict same.

**Open.**  nothing.

## `frame_btype_width`

- hash: 2335291633
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the byte width (1, 2, 4, or 8) for a known scalar btype, or 0 for unknown types.

**Needs.**  1. `irop_get_btype(op)` returns a valid IROP_BTYPE value.

**Checked by.**  1. NOTHING

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c ran 4-8 of 12 lines; the INT8/INT16/INT64/FLOAT64/default paths (1379-1382, 1386-1390) never ran; verdict same.

**Open.**  nothing.

## `frame_ev_operand`

- hash: 17dfbf69ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends to the event list the liveness event (USE, WRITE or REF, with byte range when known) that one classified operand of one instruction makes on frame object t; a store, memset/memcpy destination or sret result through a known address is a WRITE of known bytes, anything else a USE (width 0 = whole object) or, for pointer-passing ops, a REF.

**Needs.**
1. A WRITE covers only bytes the instruction certainly stores (offset and width exact, store really executed at that index).
2. A USE's width is at least the bytes the instruction reads (width 0 where unsure).
3. `rel` for a pointer vreg (VAL/DEREF) is the true offset at every use: the vreg has one definition and nothing else moves it (postinc, address-taken, asm).
4. Direct frame operand: frame_operand_offset names the same slot the backend will address (llocal slots hold a pointer, not the pointee).
5. A call's WRITE (memset/memcpy/sret) has the exact byte count, lands on the call index, and sorts after the call's own USEs of the same object.
6. Ops that pass a pointer value on (REF only, no USE) are all in frame_op_passes_value; any other op reading a pointer operand is a USE.
7. BLOCK_COPY size is the immediate byte count; role 0 is a write of exactly that.
8. Unknown/invalid operand (rel < 0, w <= 0) degrades to a whole-object USE, never to a WRITE.

**Checked by.**
1. frame.c 1427 (WRITE only when w > 0 and role 0 of STORE/ASSIGN/VLA_SP_SAVE/BLOCK_COPY), 1438 (rel >= 0 and writes > 0); frame_precise_lifetimes 1560-1575 (partial writes only kill when the read bytes are covered); frame_ev_cmp sorts USE first.
2. 1417 frame_btype_width (btype of the operand); 1421 block copy size. NOTHING for `_Complex` (open report frame-complex-read-counts-half-the-bytes.md names it; I did not run it), llocal operands.
3. frame.c 2538-2545 (vdefs == 1, not lval, not addr-taken, TEMP/VAR only), 1411. NOTHING for ops that modify the base register without a dest (LOAD/STORE_POSTINC): none exists before frame_relayout in my dumps, not proven.
4. frame_operand_concrete 655-660 (no vreg, not param, STACKOFF/local tag); NOTHING for llocal width (frame_classify treats llocal as MEM).
5. frame.c 2597-2616 (size from sret_calls or constant size argument of a named memcpy/memset family helper), frame_ev_cmp.
6. 1448 list; unlisted ops fall to USE (1454), which is the conservative side.
7. 1420-1421, 1443-1446.
8. 1423-1424.

**Tried.**
- 3 (partial stores via pointer, int/long long/char/short/float/double/bitfield, in loops with a competing array): p1.c, p3.c, p4.c, p8.c: same.
- 1/5 (memset/memcpy/memmove partial writes, sret into middle of array, sret with unknown offset, overlap memcpy of two non-escaping arrays): p2.c, p6.c, p7.c: same.
- 7 (BLOCK_COPY from const initialiser, partial overwrite afterwards): p5.c: same.
- 2 (struct STRUCT btype copy *px = y, 3-byte struct): p4.c: same.

**Open.**  Lines 1436-1441 (FUNCPARAMVAL REF + call WRITE) reached by p2.c, p6.c and p7.c; 1445-1446 (BLOCK_COPY dest as pointer/address operand) never ran; 1412 (pointer vreg rel lookup) ran in p2, p4, p6, p7. LOAD/STORE_POSTINC and llocal operands not exercised (could not find a program that reaches them before the layout). Only 8 programs; weak: most "same" results say the conservative fall-backs held, not that every condition is guarded. I did not read the earlier card.

## `frame_ev_cmp`

- hash: cc20b9ddb0
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Comparator for qsort: orders events by instruction index, with USE events before WRITE events within the same instruction.

**Needs.**  1. Both arguments are FrameEv structs (guaranteed by qsort's caller).

**Checked by.**  1. `frame.c: frame_precise_lifetimes` (the caller passes FrameEv arrays to qsort)

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c ran all 6 lines; verdict same.

**Open.**  nothing.

## `frame_is_copy_helper`

- hash: 6dab3538d9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the callee of a call instruction is a recognized library block-copy helper (memcpy, memmove, __aeabi_memcpy, etc.); returns 0 otherwise.

**Needs.**  1. The callee operand is IROP_TAG_SYMREF.
2. The symbol resolves to a library helper via ir_opt_helper_table_name.
3. The resolved name matches one in the names table.

**Checked by.**  1. L1663
2. L1666
3. L1667-1669

**Tried.**  r1_3.c, r1_4.c, r1_5.c, r2_1.c, r2_2.c, r1_1.c, r1_2.c ran 7-8 of 10 lines; the success path (1668-1669) never ran; verdict same. No program produced a FUNCCALLVOID to a recognized copy helper.

**Open.**  nothing.

## `frame_ptr_to_start`

- hash: 966a52d7cc
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns the segment id if operand `a` names the start of its segment (either as a direct frame offset equal to seg.start, or as a vreg whose vrel is 0); sets `*def` to the defining instruction for the vreg case; returns -1 otherwise.

**Needs.**  1. `fl->bottom` is valid.
2. `id` is a valid segment index (for the FOP_ADDR path) or valid vreg index (for the FOP_VAL path).
3. vseg/vrel/vdef_at arrays are sized for the vreg's type and position.

**Checked by.**  1. `frame.c: frame_find_copies` (guarantees fl->bottom from the frame layout)
2. `frame.c: frame_find_copies` (id comes from frame_classify which bounds-checks)
3. `frame.c: frame_lifetimes` (allocates vseg/vrel/vdef_at for all valid vregs)

**Tried.**  No program ran this function (all verdicts list it under "did not run"). The caller `frame.c: frame_find_copies` at L1789/1791 is only reached when frame_is_copy_helper returns 1, which no program achieved.

**Open.**  nothing.

## `frame_insn_touches`

- hash: c2903e9813
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.**  Returns 1 if instruction `j` touches segment `d` (by address, bytes, or a pointer taint), excluding NOPs and FUNCPARAMVALs belonging to call `i`.

**Needs.**  1. `j` is a valid instruction index.
2. `d` is a valid segment index.
3. The operand pool is correctly sized (checked at L1714).

**Checked by.**  1. `frame.c: frame_find_copies` (iterates j from ddef+1 to i, both valid)
2. `frame.c: frame_find_copies` (d comes from frame_ptr_to_start which returns valid ids)
3. L1714

**Tried.**  No program ran this function (all verdicts list it under "did not run"). The caller `frame.c: frame_find_copies` at L1813 is only reached when frame_is_copy_helper and frame_ptr_to_start both succeed, which no program achieved.

**Open.**  nothing.

## `frame_add_copy`

- hash: 5d5f3c35b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one copy record (at, from, positions, dst, src, its inline insn list) to the FrameLive copy tables, growing them in steps of 64.

**Needs.**
1. Every per-copy array has room for index ncopy before the stores (lines 1747-1757).
2. All arrays grow together and stay the same capacity; ncopy only grows by 1, so ncopy%64==0 is hit exactly at each boundary.
3. copy_insns has room for ncopy_insns+ninsns ints before the memcpy; insns is non-NULL when ninsns>0.
4. copy_tfirst equals the current ncopy_touch and copy_tcount starts at 0, so the caller's touch loop can append.
5. The record fields are in the caller's meaning (at/from/pos/d/s are valid object and instruction indices).
6. Reset (line 2920) leaves ncopy at 0 so the %64 test matches the freed/NULL arrays.

**Checked by.**
1. 1732-1746 (realloc of all 11 arrays, copy_precise by byte count cap).
2. 1732-1746, 1764; the only writer of ncopy is 1764 and the reset at 2920.
3. 1758-1763 (realloc to exact size); callers 1820 (NULL,0) and 2344 (insns, ni from the word-copy run).
4. 1748-1749, 2366-2369.
5. NOTHING here; the callers frame.c: frame_global_copy (1820) and frame_word_copy (2344) decide it (see open reports word-copy-run-misses-call-write.md).
6. 2911-2920 (frees and NULLs the arrays, ncopy = 0).

**Tried.**  Condition 5 is a caller's job, not this function's. Sonnet ran no program; the verifier added out/a3.c: 70 whole-object copies `D = S` of a 64-byte local (S dead after the copy, D born there) in one function plus one in another, each recorded through frame_find_copies (1820): same, 31 of 31 lines ran, so the ncopy % 64 growth (1732-1746) ran too.
1, 2, 3, 4: a3.c (growth at 64 records, both the NULL/0 and the insns form): same.

**Open.**  1758-1763 (ninsns > 0, the word-copy caller at 2344) ran in a3.c but was not attacked on its own. tcc_realloc is assumed to abort on OOM (not read).

## `frame_find_copies`

- hash: 3f56689cd1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records whole-object memcpy/memmove calls between two non-escaped frame objects where the call is the source's last use and the destination's first, so frame_colour can give both the same bytes and drop the copy.

**Needs.**
1. The callee is the library memcpy/memmove (dst, src, n) helper.
2. Neither argument is volatile.
3. Both pointers name the start of a frame segment (directly, or a once-defined vreg with offset 0); the two segments differ.
4. Neither segment is pinned or escaped (no other code can reach its bytes), and 0 < len <= both sizes.
5. The source is not used after the call, on any path including loop back edges (last use == this call).
6. The destination is not used before the call, including loop-carried uses (first use == the call, or the pointer's def).
7. When the destination is a pointer vreg, its def is before the call in the same block with nothing between touching the destination.
8. Source and destination ranges do not overlap in a way that matters (distinct segments).

**Checked by.**
1. 1774 (frame_is_copy_helper, library name only)
2. 1786 (idx < 2 only; a volatile len cannot matter)
3. 1795, frame_ptr_to_start 1687/1692 (vrel == 0)
4. 1801
5. 1803 (gs->last); loop extension itself lives in frame_lifetimes (not reviewed)
6. 1818 (gd->first)
7. 1809 and 1812-1815
8. 1795 (d == s) and distinct segments

**Tried.**  (judge: all "same", no hit)
- a1/a2, d1 f/g/m: copy in a loop / goto loop with the destination modified or read next iteration, source modified after: the copy was refused at 1801/1803 (not shared).
- c1 f,g,h,k,m: straight-line struct copy, source modified through an alias after, destination tail preset, partial memcpy with source tail read after: ran to frame_add_copy, correct output.
- d1 h,p,q: conditional copy, source overwritten by another copy after, copy chain A->B->C: correct.
- e1: head of a bigger object (W.t) copied, with A.tail read after / B.tail set before: correct.
- e2: volatile destination (refused at 1786), by-value parameter source, pointer chosen by ?:, interior pointer into D, struct returned by call: correct.
- f1: pointer to D defined first then D touched through another pointer before the copy: correct.

**Open.**  The reject paths 1810 (pointer def in another block / after the call) and 1815 (destination touched between def and call) never ran: every program that touched D first made it escaped or the call was no longer a memcpy call. Tiny structs become word copies (frame_find_word_copies, not in this card). Lifetime computation (frame_lifetimes: first/last, escaped, pinned) was assumed, not reviewed; open reports about it (ret-temp-argument-not-escaped, word-copy-run-misses-call-write) not retried. Weak: the code ran only on simple shapes.

## `frame_unit_hot_first`

- hash: 7648915f13
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Orders two unpinned colouring units by refs per byte (cross-multiplied in int64), then by refs, then by start; hottest first.

**Needs.**  1. Cross products cannot overflow: refs and size are ints, product held in int64.
2. The relation is a strict weak order (transitive), so tcc_qsort is well defined: needs every unit size > 0.
3. frame_units_gl points at the unit array while sorting and indexes are valid unit numbers.

**Checked by.**  1. line 2847 (int64 casts).
2. unit size is end-start with end = start+size, size from a live segment (frame_colour builds u[]); a size-0 segment would make 0 == 0 compare equal to anything, breaking transitivity. Not shown reachable; a wrong order only changes packing quality, not correctness of the layout (frame_place checks overlaps).
3. frame_colour sets frame_units_gl = u before tcc_qsort (line 3045) and clears it after.

**Tried.**  Read the caller; the order only affects placement choice, frame_place decides overlaps, so no miscompile program was written. Verifier: out/p1.c-p5.c (sibling-scope arrays, struct copy chains, memcpy chains, word copies) ran it (5-7 of 8 lines): same.

**Open.**  Whether size-0 live segments exist (not checked, effect is only packing).

## `frame_grp_find`

- hash: b7af08a333
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Union-find root with path halving.

**Needs.**  none beyond the types: grp[s]==s for roots, grp is acyclic (grp[other]=keep only with both roots, caller line ~3011).

**Checked by.**  line 3011 links root to root.

**Tried.**  Verifier: out/p3.c-p5.c (merged word copies): 4 of 4 lines, same.

**Open.**  nothing

## `frame_grp_single`

- hash: 279aaa2918
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether root r has no member except itself.

**Needs.**  none beyond the types (r is a root).

**Checked by.**  caller passes rs/rd, roots from frame_grp_find.

**Tried.**  Verifier: out/p5.c (a precise word copy whose run stores through a pointer to one of two arrays, a TAINT_MULTI touch): 4 of 5 lines, same.

**Open.**  nothing

## `frame_groups_apart`

- hash: d6fa567d77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a copy proved only between S and D, whether every other cross pair of the two groups' members is kept apart (no escaped member, frame_objs_apart over all events).

**Needs.**  1. m has room for both member lists: ns+nd <= nseg (needs rs != rd, so groups disjoint).
2. Every pair across the groups other than (s,d) is separated, escaped members refused.
3. fl->kept exists and its liveness is complete.
4. s is in group rs and d in group rd.

**Checked by.**  1. caller line 2971 `rd == rs` continue; groups are disjoint partitions.
2. lines 2886-2887: skipped only m[i]==s && m[j]==d; escaped checked on both; frame_objs_apart with lo=1,hi=0 so every event counts.
3. frame_lifetimes sets kept (line 2734) fully built before any copy is looked at.
4. rs, rd are find() of copy_src/copy_dst at the caller.

**Tried.**  Verifier: out/p4.c, p5.c (24-byte struct copied in a branch while the source is read on the other path, so only liveness keeps them apart): 14 of 15 lines, same. Read all lines against frame_objs_apart's contract; no gap found independent of the open reports (frame_rpo asm-goto edges, complex read widths feed its liveness).

**Open.**  Correctness depends on frame_objs_apart/liveness events; the open reports on those apply.

## `frame_copies_free`

- hash: ff3c72fedf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees all copy tables and the kept liveness, and zeroes the pointers and counts.

**Needs.**  none beyond the types.

**Checked by.**  kept is always fully initialised (line 2734-2740) so frame_obj_live_free sees L->out; every pointer is nulled after free (double call safe).

**Tried.**  Verifier: out/p1.c-p5.c: 27 of 27 lines, same.

**Open.**  nothing

## `frame_record`

- hash: bc4cc59713
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the aligned frame offset for a new object of `size` bytes below `loc` and records it (offset, extent incl. alignment pad and guard byte, size, flags) in ir->frame_objs.

**Needs.**
1. off = (loc-size-guard)&mask is aligned per mask and below loc.
2. The record extent [off, loc) covers the object plus its guard byte whenever guard is on (optimize>0, no debug, no bchecks).
3. Object word alignment is not lost by the guard (mask&=-4 for size>=4).
4. The array grows with the right byte size (5 words per record).
5. A zero-size object (no record) must not be mistaken by tcc_ir_frame_note_type for the previous record.

**Checked by.**
1. line 74 (mask is -align from callers).
2. line 68 and 74, o[1]=loc-off at 86.
3. lines 72-73.
4. lines 79-83 (sizeof int32_t * FRAME_OBJ_WORDS * cap).
5. NOTHING in this function: size 0 and guard 0 gives off==loc, no record (line 77), so note_type can attach to the previous record.

**Tried.**  Programs p1-p3: structs with nested padding, bit-fields, unions, packed, inline expansions, sret temps at -O1/-O2/-Os; all same. For 5: tried p4 (empty struct local under -g, no guard) but `-g` via #pragma comment(option) crashes tcc (out/p5_pragma_g_crash.c) so it could not be judged (judge: p4.c `error`, tcc segfault in tcc_debug_end; known bug pragma-option-g-crashes-in-tcc-debug-end.md; p5 is `rejected`, the hosts reject the pragma).

**Open.**  Whether an empty-struct local plus a fully covered previous object under -g -O1 lets note_type mark every byte of the previous object padding (padding_map would then return all-pad with noted==objs). Not demonstrated.

## `frame_cover_bytes`

- hash: 8e8e987f31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets bits lo..hi-1 (clipped to n) in the coverage bitmap `cov`.

**Needs.**
1. cov has at least (n+7)/8 bytes.
2. lo is not negative.

**Checked by.**
1. caller tcc_ir_frame_note_type: nbytes=(ext+7)/8 and n=ext (line 150, 154).
2. NOTHING: at+f->c is never negative for a laid-out struct.

**Tried.**  p1-p3 (bit-field and array members) same.

**Open.**  nothing

## `frame_cover`

- hash: 6ede28d271
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks in `cov` every byte of type `t` at `at` that some member occupies: struct members, array elements, bit-field units and reached bits; any other type, depth>=8 or unknown size marks all of its bytes.

**Needs.**
1. Every byte a member occupies is marked (the padding map must never call a member byte padding).
2. Unions mark the union of all members.
3. Bit-field bytes beyond the declared storage unit are marked.
4. Too deep or unknown-size types mark everything.
5. Array stride equals the element's type_size.

**Checked by.**
1. lines 113-118, 126-127, 131.
2. all members iterated at 113-115 (union members share c).
3. line 117.
4. line 111/121 depth<8, line 107 size<=0 returns (zero-size member occupies no byte), 131 fallback.
5. line 123-126 (type_size includes tail padding).

**Tried.**  p1: nested struct arrays, bit-fields with a following char, union with struct, packed struct inside a struct, struct with short,short,char; stores in different orders and whole-struct copies at -O1/-O2/-Os: same.

**Open.**  Complex/vector members not run; a struct member of type with size 0 is skipped on purpose.

## `tcc_ir_frame_note_type`

- hash: dea0eadc9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a padding record (offset, extent, bitmap of bytes no member covers) for the most recently recorded frame object if any byte of its extent is uncovered.

**Needs.**
1. The most recent record is the object of `type` (off matches, the object was just allocated with that type).
2. Called at most once per record, and once for every record whose type has padding.
3. ext clipped to FRAME_PAD_MAX; bytes beyond count as member bytes.
4. The extent bytes above the object (alignment, guard) are marked padding.
5. Buffers grow correctly (pads: 3 words each; bits: len+nbytes).

**Checked by.**
1. line 147 compares only the offset: a zero-size allocation that made no record would match the previous record (NOTHING for that path).
2. NOTHING in this function (padding_map's noted==objs compare line 214 makes a double note conservative).
3. line 150.
4. cov only gets type bytes (155); the rest of ext is inverted at 177.
5. lines 161-170.

**Tried.**  p1-p3 same. Zero-size local under -g could not be run (pragma -g crashes tcc).

**Open.**  See frame_record 5: empty-struct local after a fully covered object with no guard.

## `tcc_ir_frame_padding_map`

- hash: 6b4261e42d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills pad[0..hi-lo) with the bytes that are padding in every object recorded at lo and returns 1 if any, else zeroes pad and returns 0.

**Needs.**
1. Every frame object overlapping [lo,hi) starts at lo (else no answer).
2. Every such object has had its type noted; objects without a pad record keep all bytes.
3. The layout was not relaid (frame_relaid).
4. A byte is padding only if padding in all objects sharing lo (AND).
5. hi-lo bytes in pad.

**Checked by.**
1. lines 192-195.
2. line 214 (noted != objs), counting equality only; a double note plus an un-noted record at the same lo could balance (NOTHING for that).
3. line 186.
4. line 208.
5. line 185 (callers allocate hi-lo).

**Tried.**  p1-p3: struct copies with padding, sibling-block reuse of an offset, inlined bodies: same.

**Open.**  Double-note balance case unreachable in programs tried.

## `tcc_ir_frame_padding`

- hash: e3cc520756
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the padding map of [lo,hi) as a 64-bit mask, 0 when unknown or wider than 64 bytes.

**Needs.**
1. hi-lo<=64.
2. Same as padding_map.

**Checked by.**
1. line 228.
2. delegated.

**Tried.**  p1-p3 same (SRA path).

**Open.**  nothing

## `tcc_ir_frame_alloc`

- hash: 6f7f193d85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls frame_record with flags 0 / FRAME_OBJ_ARG_COPY / FRAME_OBJ_RET_TEMP.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `tcc_ir_frame_alloc_arg_copy`

- hash: 48a941a0ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls frame_record with flags 0 / FRAME_OBJ_ARG_COPY / FRAME_OBJ_RET_TEMP.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program can run it: the tree has no caller (only the declaration in source/ir/tccir.h:1583; verifier grep).

**Open.**  Dead code; nothing to test until a caller appears.

## `tcc_ir_frame_alloc_ret_temp`

- hash: b61114ded3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls frame_record with flags 0 / FRAME_OBJ_ARG_COPY / FRAME_OBJ_RET_TEMP.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `tcc_ir_frame_scope_end`

- hash: 4d42f4893e
- status: draft
- report: ra-branch-thread-stale-frame-scope-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives every unscoped frame object recorded since first_obj (except the one at `keep`) the scope end insn+1.

**Needs.**
1. Only objects not already scoped get an end.
2. The index fits the 26-bit field.
3. first_obj is the count before the expansion.
4. The end instruction index is moved by later passes (scope_remap/insert).

**Checked by.**
1. line 264.
2. line 259 (note insn=2^26-1 passes here but frame_scope_get reads it back as unscoped: unreachable size).
3. caller call.c: inl_first_obj.
4. other functions in frame.c (not in this group); open report ra-branch-thread-stale-frame-scope-end.md.

**Tried.**  p3: always_inline body with an escaped local array called twice, sret temps between: same.

**Open.**  Overflow edge at 2^26-1 instructions not reachable.

## `tcc_ir_frame_scope_block`

- hash: ed8141b211
- status: draft
- report: switch-head-leaves-frame-scopes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Ends every still-unscoped object since first_obj at `end` and records the block start in o[4].

**Needs.**
1. Objects of inner blocks/inlined bodies keep their ends.
2. start<=end and end fits.
3. Block start is moved when instructions are inserted before it.

**Checked by.**
1. line 282.
2. line 277 (same 2^26-1 mismatch as scope_end).
3. outside this group.

**Tried.**  p1-p3: nested blocks and loops, same.

**Open.**  Switch-head interaction is in an open report.

## `frame_scope_get`

- hash: ee2cf8d220
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the scope end instruction or -1.

**Needs.**
none beyond the types

**Checked by.**
n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `frame_scope_set`

- hash: 616223cb85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores a new scope end, keeping the low 4 flag bits.

**Needs.**
none beyond the types

**Checked by.**
n/a

**Tried.**  n/a (trivial)

**Open.**  nothing

## `tcc_ir_label_note`

- hash: 2f28bf747b
- status: draft
- report: switch-ipc-replay-orig-index-zero-breaks-labels.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a label record {jind, jind, jind} (original anchor index, current index, carried index).

**Needs.**
1. jind equals the orig_index of the next instruction.
2. Table grows correctly (IR_LABEL_WORDS).

**Checked by.**
1. caller block.c line 1542-1543 (gind()).
2. lines 313-317.

**Tried.**  p2, p3: computed goto tables, labels in inlined bodies: same.

**Open.**  Duplicate orig_index issue is the open report switch-ipc-replay-orig-index-zero-breaks-labels.md.

## `label_resolve`

- hash: 651183f213
- status: draft
- report: switch-ipc-replay-orig-index-zero-breaks-labels.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the instruction whose orig_index equals the anchor l[2], stores and returns its index; else returns the carried l[1].

**Needs.**
1. The anchor orig_index is unique among instructions.
2. When the anchor is gone, l[1] was kept up to date by renumberings.

**Checked by.**
1. NOTHING here (first match wins); open report switch-ipc-replay-orig-index-zero-breaks-labels.md.
2. other functions (label_sync/scope_remap).

**Tried.**  p2/p3 label resolution ran all lines but 335: same.

**Open.**  Behaviour after passes that delete the anchor not studied beyond that.

## `tcc_ir_label_insn`

- hash: e498499c6b
- status: draft
- report: switch-ipc-replay-orig-index-zero-breaks-labels.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the current instruction index of the label defined at `jind`, or -1 if never noted.

**Needs.**
1. The label record's anchor orig_index names exactly one instruction (or, once gone, l[1] was carried through every renumbering).

**Checked by.**
1. frame.c: label_resolve takes the first instruction with that orig_index (329-334); uniqueness is left to passes that duplicate code (see switch-ipc-replay-orig-index-zero-breaks-labels.md); l[1] fallback kept by tcc_ir_frame_scope_remap/insert.

**Tried.**  p1.c is unclean (the goto into the loop body skips `int i = 0`, i is read uninitialised: the hosts disagree). p2.c, p3.c (computed goto into a loop body, unrolled/rotated): same.

**Open.**  Duplicating passes (unroll, partial unroll) that copy orig_index were not attacked individually.

## `tcc_ir_label_sync`

- hash: c94b3d055a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Refreshes every label's index from its anchor before a pass renumbers.

**Needs.**
1. Called before every renumbering that calls frame_scope_remap (compact_nops, sra, regalloc_phi).

**Checked by.**
1. Callers: compact_nops.c:45, sra.c:1079; regalloc_phi caller not checked.

**Tried.**  p2.c, p3.c: same.

**Open.**  Not every renumbering pass checked for a missing sync call.

## `tcc_ir_keep_label_ahead`

- hash: 6f88fb04ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  After inserting at `pos`, retargets jumps, switch entries, labels and the is_jump_target flag from pos+1 to pos.

**Needs.**
1. Caller already inserted at pos (and shifted scopes/labels via insert).
2. Every entry kind is retargeted: JUMP/JUMPIF, switch tables, labels; IJUMP has no static target.
3. Jumps inside the inserted instruction at pos itself are not retargeted wrongly (the inserted instruction is not a jump to pos+1).

**Checked by.**
1. callers sret_nrvo.c:403, load_cse.c:123.
2. lines 361-389 cover all entry kinds.
3. NOTHING (caller-guaranteed: inserted ops are not jumps).

**Tried.**  p2/p3 never reached it. out/fr4.c (verifier: struct returns via sret and NRVO, constant-count loops with block-local arrays, several address-taken locals): same, 9 of 22 lines (no jump, switch entry or label at pos+1).

**Open.**  Needs an NRVO or load-CSE insert in front of a label/switch target; not attacked.

## `tcc_ir_frame_scope_insert`

- hash: 951c1800d5
- status: draft
- report: ra-branch-thread-stale-frame-scope-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Shifts label positions and frame-object scope ends/starts for one instruction inserted before `before_idx`.

**Needs.**
1. Every index held outside the array moves like a jump target.
2. Callers pass the same index as the real insertion.

**Checked by.**
1. lines 397-411 (exec scope, labels, frame objs).
2. callers loop_ir_mutate.c:78, loop_detect.c:393; others not checked.

**Tried.**  out/fr4.c (verifier: struct returns via sret and NRVO, constant-count loops with block-local arrays, several address-taken locals): same, 10 of 13 lines (no label moved).

**Open.**  The known open ra-branch-thread-stale-frame-scope-end.md is a caller missing the call.

## `tcc_ir_frame_scope_remap`

- hash: 7b71b1876b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Renumbers label positions and frame scope starts/ends through an old-to-new map; deleted slots map to the next survivor.

**Needs.**
1. map[i] valid for i < old_n; labels positions < old_n or equal.
2. Label anchor orig_index refreshed after the remap (caller ran label_sync first).

**Checked by.**
1. loops bounded by old_n (422, 441, 452).
2. caller-guaranteed: compact_nops.c:45 / sra.c:1079.

**Tried.**  p2.c, p3.c: same (26 of 29 lines ran).

**Open.**  Negative/oversized o[4] values not constructed.

## `tcc_ir_frame_scope_widen`

- hash: 69112d3184
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Extends scope ends and block starts inside [lo,hi] to cover a duplicated or reordered range.

**Needs.**
1. Ends or starts within the range are widened; ends exactly at lo or outside need no change.

**Checked by.**
1. lines 472-476.

**Tried.**  out/fr4.c (verifier: struct returns via sret and NRVO, constant-count loops with block-local arrays, several address-taken locals): same, 9 of 9 lines.

**Open.**  Unrolling copies of a scope that starts before lo and ends inside not constructed.

## `tcc_ir_frame_note_sret_call`

- hash: f8351c5f19
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a call id's sret size in a grown table.

**Needs.**
1. Table grown to cover call_id; new part zeroed.
2. Size <= 0 recorded as empty.

**Checked by.**
1. 485-495 grow and memset.
2. 496-497.

**Tried.**  out/fr4.c (verifier: struct returns via sret and NRVO, constant-count loops with block-local arrays, several address-taken locals): same, 13 of 15 lines (the table never grew past 64).

**Open.**  nothing

## `frame_idx_cmp`

- hash: 36b54b76db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares two extents by start.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  out/fr4.c (verifier: struct returns via sret and NRVO, constant-count loops with block-local arrays, several address-taken locals): same, 3 of 3 lines.

**Open.**  nothing

## `tcc_ir_frame_object_size_at`

- hash: 5545ddb2f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the size of the frame object starting at `start`, or -1 (also after relayout).

**Needs.**
1. frame_objs are not stale (frame_relaid guards after relayout).

**Checked by.**
1. line 508.

**Tried.**  out/fr4.c (verifier: struct returns via sret and NRVO, constant-count loops with block-local arrays, several address-taken locals): same, 6 of 7 lines.

**Open.**  Two objects with the same start give the first one's size.

## `tcc_ir_frame_object_at`

- hash: 0c5acec204
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the merged extent of frame objects containing `off`.

**Needs.**
1. Cached index matches current objects (checked by count only).
2. Merge keeps overlapping extents union; binary search over sorted disjoint ranges.

**Checked by.**
1. 520 compares counts only: a same-count change of start/size is not noticed; frame_relaid guard 518.
2. 533-542, 548-562.

**Tried.**  p2.c, p3.c ran the lookup; same.

**Open.**  Same-count object resize before relayout not constructed.

## `frame_name_returns_twice`

- hash: 9b53281a40
- status: draft
- report: returns-twice-attribute-ignored-name-list.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if the (underscore-stripped) name is in GCC's returns-twice list.

**Needs.**  1. Every returns-twice callee is recognised.

**Checked by.**  1. NOTHING for the returns_twice attribute or other names (the known report returns-twice-attribute-ignored-name-list.md).

**Tried.**  p2.c, p3.c, fr4.c ran it (printf, memset, touch names): same.

**Open.**  The name list ignores the returns_twice attribute: known.

## `tcc_ir_calls_returns_twice`

- hash: 5ef44c0c9b
- status: draft
- report: returns-twice-attribute-ignored-name-list.md, tail-recursion-loops-over-library-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if the function contains a setjmp op or a direct call to a returns-twice name.

**Needs.**
1. Every returns-twice call is seen: indirect calls and the attribute are not.

**Checked by.**
1. NOTHING for indirect calls / attribute (known report).

**Tried.**  Not re-reproduced, per task.

**Open.**  Tail-call op forms not looked at.

## `frame_obj_cmp`

- hash: 993002d36f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Compares two frame objects by start.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  out/fr4.c (verifier: struct returns via sret and NRVO, constant-count loops with block-local arrays, several address-taken locals): same, 3 of 3 lines.

**Open.**  nothing

## `frame_offset_align`

- hash: e162783a37
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Largest power of two <= 8 dividing off.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  none

**Open.**  nothing (off=0 gives 8; negatives OK in two's complement)

## `frame_seg_find`

- hash: bd6dc943d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binary search for the segment containing off, or -1.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  none

**Open.**  Assumes disjoint sorted segments (built by tiling).

## `frame_build_segments`

- hash: 27448a1882
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Turns ir->frame_objs (sorted by start) into disjoint segments tiling [bottom, 0), marks live every segment an operand in the pool or an inline-asm SValue names, and pins gaps, out-of-range objects and asm-named ones.

**Needs.**
1. frame_objs is sorted by start (the `e <= cur` skip and the overlap merge assume it).
2. Segments tile [bottom, 0) with no hole: every offset an operand can name finds a segment in frame_seg_find.
3. Overlapping objects merge into one segment spanning both (end, size, kind, scope range).
4. Zero-size or nested objects do not make an empty/negative segment; 2*nobj+2 slots are enough.
5. Every operand that names a frame byte marks its segment live (a missed one lets frame_pack_runs drop a used object).
6. Frame references that are not IR operands (inline asm SValues) are live and pinned.
7. An object outside [bottom, 0) stays where it is and overlaps no movable segment.
8. The result is rebuilt identically on the second attempt (pool/frame_objs not changed between attempts).

**Checked by.**
1. frame.c:3187 tcc_qsort(frame_obj_cmp) in the caller.
2. 3134 and 3141 (gaps, tail); bottom lowered to frame_objs[0] at 3194. Checked by tiling only: no program made a gap run.
3. 3122-3130, partly: size is not clamped to e - start (o[2] <= o[1] is assumed from frame_record). Never ran.
4. 3117 (e <= cur); array size 3094. A zero-size object with s > cur yields an empty segment that frame_seg_find never returns: harmless there.
5. 3158-3163 via frame_operand_concrete (frame.c:653): vreg operands, is_param and non-STACKOFF tags are excluded by assumption.
6. 3168-3170 (ran in fs8).
7. NOTHING (3101-3115 never ran; objects always start >= bottom and end <= 0 because bottom is lowered to frame_objs[0]; the overlap of a pinned object with an earlier movable one is not pinned together).
8. frame.c:3218 caller.

**Tried.**
7. Not reachable by any program I wrote: locals, unions, partly-used structs, over-aligned objects, a 33 KB array with struct arguments (fs1-fs10).
5. Address-taken scalars and structs, arrays used by slice, scalars next to dead arrays, stack protector, empty struct and zero-length arrays: all "same" (fs1-fs6, fs9, fs10; fs7 see below).
6. asm "m" operands on locals and array elements (fs8, fs11): ran, correct (fs11's o0 is its own wrong `// expect:` lines: r = 2v+2, so m(14) returns 31 and m(5) 13, as tcc prints).
- fs7 (o0, verification): the two aligned(16) locals sit at 8 mod 16 at -O0 (known docs/bugs/overaligned-local-slot-not-aligned.md, 16 of the 20); the other 4 come from struct P's long long, aligned to 4 on the -m32 hosts (p.t at 12) and to 8 on ARM (p.t at 16): host ABI, not a bug.

**Open.**  Lines 3101-3115 (out-of-range objects), 3118-3131 (overlap merge) and 3134 (gap between objects) never ran; DFE splits tile, so I found no source of overlapping or gapped records. The weak spot is that the overlap merge takes `size` from o[2] unclamped and ORs nothing into `pinned`. The code hardly ran in its defensive branches. The over-aligned local (fs7) was the known overaligned-local-slot-not-aligned.

## `frame_word_copy_ordered`

- hash: cb8acff2e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when, with D's address escaped, no S event follows any D event (outside the run [lo,hi]) or the run on any CFG path, so S and D may share bytes.

**Needs.**
1. Every D event outside the run is in a block the entry walk reached.
2. No S event follows a D event in the same block.
3. No S event follows the run's end in the run's block.
4. No S event lies in a block reachable from a D event's block or from the run's block (loops included, so an S event in the run's own block is refused when that block is on a cycle).
5. Every S event is in a reached block.
6. The CFG has every real edge (asm goto, computed goto, setjmp return, longjmp).
7. The run lies in one block (lo, hi in `blk`).
8. D events cover every access to D's bytes through a pointer (taint of derefs).

**Checked by.**
1. 2152: `!cfg->seen[b]`
2. 2157: `block_of[y]==b && y>x`
3. 2167: `y > hi`
4. 2171-2186: the reach marking and the final scan
5. 2185: `!cfg->seen[b]`
6. NOTHING here. The caller frame_colour is skipped for label addresses, returns-twice and IJUMP (frame.c:3228). asm goto edges are the open report frame-rpo-ignores-asm-goto-edges.md.
7. frame.c: frame_find_word_copies (the run is built from moves of one block; the widening in the caller stops at bstart/bstart[blk+1]); frame_word_copy_try (2195) refuses a self-loop at 2203-2204.
8. NOTHING here (frame_ev_operand: pointer vregs tracked by vseg/vrel taint).

**Tried.**
- 8: a leaked pointer (global gp) with the writes and reads made through it before and after the copy (a1, b2): the hosts disagreed (uninitialised reads in my programs), so they proved nothing. c1, c2, d2, e1, e2 ran the function (35 of 38 lines) and agree at every level.
- 4: S read in a loop or a branch after the copy, D in a different diamond arm (d2, e1, e2): same.

**Open.**  Weak: the function ran in only 5 programs, and always refused or accepted by the first scan. Lines 2153, 2158, 2168 (D or S in an unseen block, S after D in one block) never ran. Most of my programs were "missed": the optimiser hoists the S loads into temps, so few word copies are formed. The pointer-taint condition (8) was not attacked with a derived pointer (p = &d.b, array decay). The setjmp/longjmp edge was not attacked: the caller bails out.

## `frame_word_copy_sound`

- hash: 90c5a373fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when S and D may share bytes with the word moves mv[0..nmv) deleted: it replays the run [lo,hi] on S and D as two objects and as one, and every other read of S or D and the final bytes of D must agree.

**Needs.**
1. The run is straight-line (one block, no self edge) and S's lifetime ends / D's begins inside it (caller frame_word_copy_try).
2. Every non-move instruction in the run that touches S or D (address, bytes, traced pointer) is a direct LOAD/STORE of a known byte range, else refuse.
3. Every non-move read of S or D sees the same byte value in the two-object and merged runs.
4. D's bytes at the end hold what the merged object holds.
5. A move's store and load use the same offset in S and D, and the width fits tv (16 bytes) and both sizes.
6. A call in the run cannot read or write S or D through a pointer.
7. No instruction in the run reaches S or D through an untraced pointer (loaded from memory).
8. member[] marks only the moves of this group (no foreign move skipped silently).

**Checked by.**
1. frame.c: frame_word_copy_try 2203-2213 (self edge, copy_bounds / ordered / disjoint).
2. 1918-1925 (touches, then frame_word_access, whose non-LOAD/STORE, DEREF-address and ADDR-stored cases return 0).
3. 1926-1933.
4. 1936-1938.
5. frame_find_word_copies (rel == os - gs->start, width 1..16, rel+width <= both sizes, equal btype); 1883 allocation matches.
6. 1900 for escaped D only; S is never escaped (frame_find_word_copies gs->escaped); open report word-copy-run-misses-call-write.md covers the rest.
7. frame_word_copy_ordered (a pointer to D that exists outside the run forbids S events after any D event or the run); S is never escaped.
8. frame_find_word_copies clears member[] after each group (2335-2339).

**Tried.**  (judge, DIR/out)
- Needs 2/3: arrays copied by constant-index words after a variable-index fill (c1, c3, h1-h3): byte write into a copied word, S rewritten after the copy, 1/2/8-byte and 64-bit elements: all same, rejections at 1932 or accepts without a miscompile.
- Needs 8: two destinations from one source with one D written before the other group's moves (d1-d3, e1-e4, g_*, all four segment orders): same; the guard exists (member is cleared per group), and the other group's moves are checked as ordinary reads.
- Needs 7: reasoned, not run: a write through a global pointer to an escaped D is stopped by frame_word_copy_ordered, because the address-taking is a D event outside the run.
- Struct copies (a1-a3, b1-b3), global-pointer escapes of S: missed (never reach the function: S escaped is filtered, or struct copies fold into other ops before the pass).

**Open.**  Needs 6 is guarded only for escaped D; the call-write report remains. Whether frame_word_copy_ordered holds for blocks the walk never saw (cfg->seen) was not attacked. ASM operands beyond has_dest/has_src1/has_src2/slot3 in frame_insn_touches were not tried. Weak: one function with a narrow reach; about 24 programs, half of them missed or reached only the reject paths. Struct-typed S/D never reached it.

## `frame_word_move_cmp`

- hash: 7faddeed17
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Orders FrameWordMove records by (s, d, blk, store) ascending, so frame_word_copy sees each (src, dst, block) run contiguous and in program order of its stores.

**Needs.**
1. It is a strict total order (antisymmetric, transitive, no overflow): no subtraction, only comparisons.
2. Records of one run (same s, d, blk) are adjacent after the sort, so the grouping loop at 2300 sees whole runs.
3. Within a run the order is program order (store index ascending), and no two records tie, so the result does not depend on sort stability.
4. Every field it reads is set by the only producer (the brace initialiser at 2290s), in the declared order.

**Checked by.**
1. frame.c:1839-1845: each field is compared with `!=` then `<`; all are int, so no overflow. Last key: `store < ` gives -1, `store >` gives 1, else 0.
2. frame.c:1839-1844: s, d, blk are the leading keys, in the same order the grouping loop at 2300 tests them.
3. frame.c:1845: store is the instruction index i of a STORE. The loop at ~2260 visits each i once, so store is unique per record and the order is strict. No tie, so stability (memory/sort.c) does not matter.
4. frame.c:1833 struct order {s,d,blk,load,store,rel,width} matches the initialiser {s, d, block_of[i], j, i, rel, width} at ~2287: load=j, store=i.

**Tried.**  Nothing needed a NOTHING line. Sonnet ran no programs: the function is 11 lines and every condition is settled by reading.
- v1.c (added by the verifier): `struct S { int a[3]; }` and `{ long long; int[2]; }` locals written at a variable index, then copied whole: same, 6 of 9 lines ran (only the store key decided; 1840-1844, the s/d/blk keys, never differed).

**Open.**  Not looked at: the caller's use of the sorted runs (frame_word_copy body after 2297), which is where the open report word-copy-run-misses-call-write.md sits. Weak: only v1.c runs it, and only with records of one (s, d, blk) run.

## `frame_word_access`

- hash: 99c4dadf7a
- status: draft
- report: frame-complex-read-counts-half-the-bytes.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 and fills `*seg`, `*rel`, `*width`, `*write` when instruction `x` is a direct `LOAD` or `STORE` on segment `s` or `d` within bounds whose non-memory operand neither is a frame memory slot nor carries taint of `s`, `d`, or `TAINT_MULTI`; otherwise returns 0.

**Needs.**
1. Instruction `x` is `TCCIR_OP_LOAD` or `TCCIR_OP_STORE`.
2. The non-memory operand `other` does not carry taint of `s`, `d`, or `TAINT_MULTI` and is not `FOP_MEM`.
3. `mem` is a `FOP_MEM` operand belonging to `s` or `d` with a valid concrete frame offset in `[bottom, 0)`.
4. `*width` equals the actual number of bytes accessed, `> 0`, and `[*rel, *rel + *width)` lies within `[0, seg[id].size]`.

**Checked by.**
1. `frame.c:1855-1860`.
2. `frame.c:1861-1862`.
3. `frame.c:1863,1865-1866`.
4. `frame.c:1867-1868` — EXCEPT `frame_btype_width(mem)` returns half the size for `_Complex` types (`frame-complex-read-counts-half-the-bytes.md`).

**Tried.**
- `out/probe.c` (`f_word_disjoint`: non-member `s[2] = k + 50` inside `[lo, hi]`) and `out/p_word_copy_chain.c` (`f_chain`: `b[1] += 7` and `mid = b[m & 3]`), verified with `TCC_FRAME_DBG=1` and `gcc -O2` vs `armv8m-tcc -O0..-Os`.

**Open.**  Nothing beyond `frame-complex-read-counts-half-the-bytes.md`.

## `frame_obj_live_init`

- hash: 025d6871dc
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Builds a per-segment compressed index (`first`, `count`, `idx`) over `ev->v` into `FrameObjLive *L`.

**Needs.**
1. Every event `ev->v[x].s` satisfies `0 <= s < fl->nseg`.
2. `ev->v` is already sorted in ascending instruction-index order (`e->i`), with `FEV_USE` before `FEV_WRITE` at the same `i`, so per-segment index slices `L->idx[L->first[t]..]` preserve that order.

**Checked by.**
1. `frame_ev_operand` (`frame_lifetimes:2594` `t >= 0`, `frame_classify` bounds `s < nseg`).
2. `frame_lifetimes:2735-2736` (`tcc_qsort(k->ev.v, k->ev.n, sizeof(FrameEv), frame_ev_cmp)` right before `frame_obj_live_init`).

**Tried.**  —

**Open.**  nothing.

## `frame_obj_live_free`

- hash: 9beb25fa6e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees all per-segment `out` bitarrays and the index arrays of `FrameObjLive`.

**Needs.**  none beyond the types.

**Checked by.**  `frame.c:1979-1984`.

**Tried.**  —

**Open.**  nothing.

## `frame_obj_scan`

- hash: ea90484fea
- status: draft
- report: frame-complex-read-counts-half-the-bytes.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Scans object `t`'s events in block `b` strictly after instruction `after`, returning 1 if any unread-after-overwrite byte is used first, 0 if the whole object is overwritten or killed first, or -1 if neither occurs before the block ends.

**Needs.**
1. `L->idx + L->first[t]` is sorted ascending by `e->i` (so binary search finds the first event with `e->i > after && e->i >= lo`) and `FEV_USE` precedes `FEV_WRITE` at the same instruction `i`.
2. For `size <= 64`, `cover` tracks bytes `[0, size)` written after `after` without 64-bit shift UB; for `size > 64`, only full-object writes (`e->off <= 0 && e->off + e->width >= size`) or `FEV_KILL` kill, and any `FEV_USE` returns 1.
3. Each `FEV_USE` event's `e->width` covers all bytes the instruction actually reads (for `size <= 64`).

**Checked by.**
1. `frame_lifetimes:2736` (`frame_ev_cmp` sort) + `frame.c:2002-2010` (binary search) + `2013` (`e->i < hi`).
2. `frame.c:2012,2017-2018,2022,2026-2033`.
3. NOTHING when `e` comes from a `_Complex` operand (`frame_btype_width` returns half the size, `frame-complex-read-counts-half-the-bytes.md`).

**Tried.**
- `out/probe.c` (`f_word_disjoint`), `out/p_word_copy_chain.c` (`f_partial_and_large` with byte writes and >64-byte `big[20]`), `out/p_place_spans.c`.

**Open.**  Nothing beyond `frame-complex-read-counts-half-the-bytes.md`.

## `frame_obj_out`

- hash: 6b8ee1a265
- status: draft
- report: frame-rpo-ignores-asm-goto-edges.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Computes and caches `L->out[t][b]`, whether object `t` may be read along some CFG path starting from the exit of block `b`.

**Needs.**
1. `cfg->succ` contains every control-flow edge out of every reachable block, and `cfg->post` lists all reachable blocks in post-order.
2. `gk[b]` accurately classifies block `b` as transparent (0), kill (1), or gen (2) via `frame_obj_scan(fl, L, t, b, cfg->bstart[b] - 1) + 1`.
3. Unreachable blocks (`!cfg->seen[b]`) conservatively report `out[b] = 1`.

**Checked by.**
1. `frame_rpo` (`frame.c:1117-1245`), EXCEPT `frame_rpo` omits `asm goto` edges (`frame-rpo-ignores-asm-goto-edges.md`).
2. `frame.c:2048-2049,2054-2063`.
3. `frame.c:2065-2067`.

**Tried.**
- `out/probe.c` (`f_word_disjoint` with `if`/`else` blocks after copy) and `out/p_word_copy_chain.c` (`f_chain`, `f_partial_and_large`).

**Open.**  Nothing beyond `frame-rpo-ignores-asm-goto-edges.md`.

## `frame_obj_live_at`

- hash: 4a710e333c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if object `t` may be read after instruction `x` (or before `x` when `before` is nonzero), and 0 if it is dead there.

**Needs.**
1. `x` is a valid instruction index with `0 <= b = L->cfg->block_of[x] < L->cfg->nb`.
2. In-block scan from `before ? x - 1 : x` decides intra-block liveness (`>= 0`), falling back to `frame_obj_out(fl, L, t)[b]` when transparent (`-1`).

**Checked by.**
1. Callers pass valid IR instruction indices `[0, n)` (when `before == 1` and `x == 0`, `after = -1` scans from the start of block 0).
2. `frame.c:2077-2078`.

**Tried.**
- `out/probe.c` (`f_word_disjoint`), `out/p_word_copy_chain.c` (`f_chain`, `f_partial_and_large`).

**Open.**  nothing.

## `frame_objs_apart`

- hash: 5b389e17ea
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 when, outside `[lo, hi]` (or everywhere if `lo > hi`), neither non-escaped object `a` nor `b` is written or non-`LOAD`-used while the other is live after that instruction, and no instruction touches both.

**Needs.**
1. Neither `a` nor `b` has escaped (`!seg[a].escaped && !seg[b].escaped`), so all reads/writes appear in `ev`.
2. Any event of `t` outside `[lo, hi]` that is not `FEV_REF` and not a `TCCIR_OP_LOAD` `FEV_USE` requires the other object `o` to be dead after `e->i` (`!frame_obj_live_at(fl, L, o, e->i, 0)`) and not also touched at `e->i`.
3. Note: skipping `FEV_USE` on `TCCIR_OP_LOAD` is sound provided any prior write to `o` outside `[lo, hi]` saw `t` live (checked by 2) and any write inside `[lo, hi]` left `t` dead on exit (`frame_word_copy_disjoint`).

**Checked by.**
1. Callers: `frame_word_copy_disjoint` (called only when `!gd->escaped`, with `!gs->escaped` checked at `frame.c:2277`) and `frame_groups_apart` (`frame.c:2887` checks `!escaped` on both).
2. `frame.c:2096-2106`.
3. `frame.c:2098` + `frame_word_copy_disjoint:2115`.

**Tried.**
- `out/probe.c` (`f_word_disjoint`: `d` written/read before `lo`, `s` overwritten/read after `hi`), `out/p_word_copy_chain.c` (`f_chain`, `f_partial_and_large`).

**Open.**  nothing.

## `frame_word_copy_disjoint`

- hash: a605888240
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 when non-escaped `d` is dead entering `lo`, `s` is dead leaving `hi`, and `s` and `d` are kept apart by `frame_objs_apart` outside `[lo, hi]`.

**Needs.**
1. `!gd->escaped && !gs->escaped` (checked by caller `frame_word_copy_try` and `frame_find_word_copies`).
2. `d` is dead before `lo`, `s` is dead after `hi`, and `frame_objs_apart(fl, L, s, d, lo, hi)` holds.

**Checked by.**
1. `frame.c:2277` (`!gs->escaped`) and `frame.c:2208` (branches on `gd->escaped`).
2. `frame.c:2115-2116`.

**Tried.**
- `out/probe.c` (`f_word_disjoint`: `s` and `d` coalesce with `unit=0 -> -16` at `-O1`), `out/p_word_copy_chain.c` (`f_chain`).

**Open.**  nothing.

## `frame_copy_bounds`

- hash: 58d611e2d1
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if, in either source order or RPO, `gs`'s lifetime ends by `hi` and `gd`'s begins at or after `lo`.

**Needs.**
1. In the chosen order (source or RPO), every loop enclosing references of both `gs` and `gd` has already widened both lifetimes across the loop's back edge (or `frame_precise_lifetimes` has preserved live-across loop blocks in the hull).

**Checked by.**
1. `frame_lifetimes:2699-2727` (back-edge widening in both orders) and `frame_precise_lifetimes:1617-1635`; tested in `frame.c:2126`.

**Tried.**
- `out/probe.c` (`f_escape_and_bounds`), `out/p_word_copy_chain.c` (`f_chain`).

**Open.**  nothing.

## `frame_word_copy_try`

- hash: da35063bb6
- status: draft
- report: word-copy-run-misses-call-write.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Checks whether the word moves `mv[0..nmv)` in block `blk` within `[lo, hi]` may coalesce `s` and `d` into one frame slot (setting `*precise` when liveness rather than lifetime hulls proves disjointness).

**Needs.**
1. Block `blk` does not have a self-loop back edge (`cfg->succ[k] != blk`), so `[lo, hi]` executes at most once per visit.
2. Either `frame_copy_bounds` holds, or `blk` is reachable (`cfg->seen[blk]`) and either `frame_word_copy_ordered` (if `gd->escaped`) or `frame_word_copy_disjoint` (if `!gd->escaped`) holds.
3. `frame_word_copy_sound` verifies symbolic byte equivalence across `[lo, hi]` with the moves deleted (including no call inside `[lo, hi]` reading or writing `s` or `d` via a `FUNCPARAMVAL` pushed before `lo`).

**Checked by.**
1. `frame.c:2203-2205`.
2. `frame.c:2206-2212`.
3. `frame.c:2213` — EXCEPT `frame_word_copy_sound` misses calls inside `[lo, hi]` whose `FUNCPARAMVAL` precedes `lo` (`word-copy-run-misses-call-write.md`).

**Tried.**
- `out/probe.c` (`f_word_disjoint`, `f_escape_and_bounds`) and `out/p_word_copy_chain.c` (`f_chain`), verified with `TCC_FRAME_DBG=1` and `gcc -O2` vs `armv8m-tcc -O0..-Os`.

**Open.**  Nothing beyond `word-copy-run-misses-call-write.md`.

## `frame_span_start_asc`

- hash: c32c8e1dcc
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  `tcc_qsort` comparator ordering `FrameSpan` intervals by ascending `start` offset.

**Needs.**  none beyond the types.

**Checked by.**  `frame.c:2784` (`x->start < y->start ? -1 : x->start > y->start`).

**Tried.**  —

**Open.**  nothing.

## `frame_place`

- hash: bbad42485e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Places the `nm` movable `FrameUnit`s in `order` bottom-up at the lowest non-overlapping alignment-compatible offset below the lowest pinned unit, updates every unit's `new_start`, and returns the 8-byte-aligned new frame bottom.

**Needs.**
1. `ceiling` is at or below the start of every pinned unit (`<= 0`).
2. Two movable units `x` and `y` overlap iff their lifetimes overlap in both source order and RPO (`y->first[o] <= x->last[o] && x->first[o] <= y->last[o]`).
3. Each `x->align` divides 8 (since `base` is aligned to `& ~7`) and divides `x->start`, so `base + d` preserves `x->start % x->align`.
4. `spans` are sorted ascending by `start` and `d` skips every conflicting span `[start, end)` while maintaining `d ≡ x->start (mod x->align)`.
5. `base = (ceiling - height) & ~7` places all movable `[base, base + height)` below `ceiling` and keeps the returned bottom 8-byte aligned and `<= ceiling`.

**Checked by.**
1. `frame.c:2795-2798`.
2. `frame.c:2807-2808`.
3. `frame_offset_align` (`frame.c:626-632`, capped at 8, dividing `g->start`) + `frame.c:2819,2829,2833`.
4. `frame.c:2815,2820-2830`.
5. `frame.c:2833-2839`.

**Tried.**
- `out/probe.c` (`f_place_vla` with mixed alignments and pinned VLA) and `out/p_place_spans.c` (`f_spans` packing 9 units with alignments 1, 2, 4, 8 across loops into `-72`), compiled at `-O0..-Os` and checked against host `gcc -O2`.

**Open.**  nothing.
