# source/opt/flat/loop/licm.c

## `licm_move_jump_target_off_nop`

- hash: d8bd741e30
- status: draft
- report: licm-retarget-skips-inner-preheader.md, licm-hoist-moves-label.md
- by: Claude Opus 5.5, 2026-12-02
- kind: rewrites

**Says.** Every JUMP, JUMPIF and switch entry that names the NOP at `nop_pos` may name the next instruction that is not a NOP, or the
next jump target, instead.

**Needs.**

1. The instruction at `nop_pos`, and all between it and `t`, do nothing.
2. `t` is an instruction of the function.
3. All ways of naming the position move, or staying behind is harmless.
4. `is_jump_target` at `nop_pos` is set when a jump names it; nobody needs it there afterwards.
5. Nothing is inserted later between `nop_pos` and `t` that the moved jumps must run.
6. The caller's other facts (CFG, dominators, IRLoops, hoist positions) are still true.
7. Object scopes do not begin or end differently for the moved jumps.

**Checked by.**

1. `nop_pos`: both callers write the NOP in the line before (2112, 3065). Between: the `while` (596).
2. `t >= n` returns (599).
3. JUMP, JUMPIF (601-609), switch tables (610-620). IJUMP: returns (593). `asm goto` is not looked at: its label is a `label_pos`
   record, not an operand, and stays. Landing on the NOP is as good as landing on `t`, as long as 5 holds. That the record still names
   the NOP: NOTHING, see the second report; that fault is the callers', and the IJUMP test here comes too late to help.
4. A missing flag costs only the rewrite. Afterwards all from `nop_pos` to `t` are NOPs and `t` has the flag, so a scan that stops at
   flags stops before the next real instruction. Again only as long as 5 holds.
5. In `tcc_ir_hoist_invariant_field_ptr_loads`: 1850-1866 reads the jumps afresh for each loop and refuses one that enters from
   outside its range, the moved jump of an outer loop included. In `licm_run`: NOTHING. See the first report. Further hoists of the
   **same** loop are in order: they go before the NOP.
6. `licm_run`: NOTHING, the CFG is built once and only its indices are shifted. The first report. `loops`: re-detected after the run;
   `tcc_ir_hoist_invariant_field_ptr_loads` goes on with headers that may now be a NOP no jump names, and 5 covers it.
7. n/a: no instruction between the two positions; a scope starting or ending among NOPs holds no access there.

**Tried.**

- 3: `asm goto` as the back edge to a header whose first instruction is invariant (`H: t = a * b; ... JNZ(n, H)`): right. The label goes to the
  hoisted copy, which then runs again on every trip.
- 5: an outer header block with one instruction that stays (`j = m` besides the invariant): right, `t` is that instruction.

**Open.** The label report in the field pointer hoist (2095): one program, the pass did not take the loop. 3 with an `asm goto` to the emptied
header of an outer loop and a later inner hoist. The comment above `has_switch` in `licm_run` says that
`tcc_ir_insert_instruction_before` leaves switch tables alone; it does not any more. `licm_run` itself is not reviewed here.

## `licm_slot_addr_escapes`

- hash: 45d1bf0ee8
- status: draft
- report: licm-slot-read-ignores-static-chain.md, licm-hoists-volatile-slot-read.md
- by: Claude Opus 5.5, 2026-12-02
- kind: fact

**Says.** When it returns 0: no store through a pointer and no call in the loop can write a byte of `slot`.

It has one caller, `licm_slot_read_is_invariant`, which takes the 0 as a proof and the read out of the loop. 1 is always allowed.

**Needs.**

1. Every instruction that makes an address of the slot's object is seen, with all its operands.
2. An address operand that is passed over (985-988) names another object, and nobody comes from there to the slot.
3. Nobody reaches the slot without an address made in this function.
4. The found address is only ever in temps of the list, and every use of such a temp is seen.
5. An allowed use neither keeps the address nor writes in the loop.
6. The address the allowed callee returns is kept by nobody.
7. The other writes of the loop (direct store, block copy, asm, VLA) are looked at by somebody else.
8. The access may be dropped at all: not volatile.
9. `in_loop` and the block ranges are those of the present IR.

**Checked by.**

1. 972-990, `licm_quad_operands` (651): dest, src1, src2, the accumulator of MLA. The fourth operand of UMAAL, SMLAxy, SELECT, FMA and
   LOAD/STORE_INDEXED is not read: NOTHING. Lvalue operands are skipped (976): those name the slot's bytes, not its address. A
   pointer kept in a slot (llocal) counts as an address (985).
2. The slot table. `tcc_ir_stack_build` fills it after register allocation, so at `ssa:licm` it is empty,
   `ir_opt_stack_slot_range_for_offset` gives 0, and each frame address of any object counts as one of ours. `ra:licm` hoists no slot
   read (`licm_late_register_cost` wants plain registers, 2377). With a filled table the test would be wrong for `&a[4]`, the end
   of an array, which is the base of the next object.
3. NOTHING: the static chain. The first report. A called function has no other way to the frame.
4. Dest is a temp, no lvalue (995-998); at most four (999). Uses: 1035-1062, but a plain dest is skipped (1047) and the base of
   STORE_INDEXED and STORE_POSTINC is a plain dest (`T1 <-- T3 STORE_INDEXED #4`): NOTHING, and the comment above, "an lval dest is a
   store THROUGH the pointer", does not hold for them. The fourth operand: as in 1.
5. By name: `licm_name_is_noncapturing_mem` (904); outside the loop (1015); the argument itself, by instruction index (1032, 1058).
6. A result in a vreg: `licm_vreg_touched_elsewhere` (1018). A result that goes straight to memory has no vreg and counts as unused
   (933): NOTHING.
7. `licm_loop_writes_frame`, asked first (1119-1122). Not reviewed here.
8. NOTHING: not here, not in `licm_slot_read_is_invariant`, not in `licm_is_direct_slot_read`. The second report.
9. `licm_run` shifts the ranges after each loop (3141-3147). The memo `LicmSlotCtx` is new for each loop (2678-2682) and nothing is
   inserted while it lives. The key is offset and type, all that this function reads of `slot`.

**Tried.**

- 4: an LEA before the loop whose temp is the base of a STORE_INDEXED in the loop (union, struct with an array, two back edges, nested
  loops: 11 programs): right. Each access makes its own LEA, and licm cannot take such an LEA out, because the STORE_INDEXED
  counts as a second definition of the temp (2581, `def_count > 1`). No function of `tests/ir_tests/*.c` (1289 files, -O2, the IR
  after `ssa:reroll`) has the shape. One CSE of LEAs before `ssa:licm` would make it wrong code.
- 6: `gp = memcpy(&st, ...)` and `*o = memcpy(&st, ...)`: right, the result is in a temp and a STORE follows. In the same 1289 files
  the only results that are neither unused nor in a vreg are those of complex and byte-order code (`--> ?131070`), not of a mem function.
- 2: `&a[4]` with `*--p`, and arrays of different size in two scopes at one offset: right, for the reason given in 2.

**Open.** 1: no program tried for the fourth operand; whether one can be a frame address at `ssa:licm` is not clear. 2: the range test
(985-988) never succeeds, so one other frame address (`b[n & 1] = n`) keeps the read of `a[0]` in the loop: a missed rewrite. A fix must
deal with `&a[4]` first. 5: a program that defines its own `memcpy` or `memset` which keeps its argument (freestanding code) was not
tried.
- 2026-12-04 (Claude Opus 5.5): body changed (a7a1481fe1 -> 45d1bf0ee8) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `tcc_ir_hoist_invariant_global_loads`

- hash: 0587002b8e
- status: draft
- report: licm-global-load-speculates-out-of-bounds-read.md, licm-global-load-asm-goto-backedge-outside-range.md, licm-global-load-confines-loaded-pointer-to-table.md, licm-global-load-hoists-volatile-access.md, licm-global-load-ignores-alias-symbol.md, licm-global-load-ignores-asm-goto-entry.md, load-cse-confines-address-difference-to-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: rewrites

**Says.**  Replaces reads of named globals that the loop does not write with a temp loaded once in front of the loop header.

**Needs.**
1. The preheader falls through into the header and is on every entry to the loop.
2. No jump, switch table or computed goto from outside enters the loop.
3. No `asm goto` or non-local goto enters the loop or bypasses the inserted loads.
4. The loop's index range holds every block of the loop.
5. No VLA in the loop.
6. Every direct store, call, asm and other write in the loop is in the write set or makes it unknown.
7. A callee treated as const writes no memory.
8. A store through an address is attributed to the object it really writes.
9. Symbol identity equals object identity (alias, weak, global_base_share).
10. The read itself is not volatile.
11. Reads merged into one temp have the same object, offset, width, signedness and kind (complex).
12. The hoisted read is safe to execute when the loop would not have executed it.
13. Inserting instructions keeps the other loops' indices right where they are still used.

**Checked by.**
1. 420 (and loop_detect.c: preheader skips jumps only)
2. 433-438
3. NOTHING for asm goto (report); non-local goto: 433-436, as it is a JUMPIF in the IR
4. NOTHING (report asm-goto-backedge-outside-range)
5. 439
6. 321-326, 337-348, 359-366
7. 353 (func_purity.c: tcc_ir_get_func_purity)
8. 332-334, 347 with 247-278: NOTHING for a second address in the chain (load-cse-confines-address-difference-to-symbol.md, Second way) or a loaded pointer (report)
9. 344, 470: weak only; alias NOTHING (report). global_base_share: 332 refuses its constant index
10. 468: the symbol's type only (report)
11. 475, 515 (btype, addend, signedness); complex: NOTHING
12. NOTHING (licm-global-load-speculates-out-of-bounds-read.md)
13. 542 shifts only later loops; earlier ones stay stale and are read at 426: NOTHING

**Tried.**
- 12: out/spec.c (a guarded read far outside the array): hit, licm-global-load-speculates-out-of-bounds-read.md.
- 8: out/rebase.c (`a + (dst - a)` on uintptr_t): hit, the known load-cse-confines-address-difference-to-symbol.md (Second way).
- 7: const scalar functions whose results are stored to globals: same. Statics that only store a global: inferred impure. Store through a stack-passed pointer: inferred impure.
- 8 (VAR or escaped local pointer as store destination): front end loads the pointer into a temp, write set unknown; no diff.
- 11: _Complex float/double reads in a loop: same (rewrite ran). _Complex int/char: hoist code hardly ran.
- 3: nested-function goto to a label at the loop: the IR has a JUMPIF to it, no diff.
- 6: va_arg on a global va_list, block-scope extern, struct member store through `&s`: same.
- 13: not attacked; by reading, a stale earlier range only lets an inner preheader pass the nesting test, where the fresh load still sits in front of its loop.

**Open.**  No counted program ran 408-410 (null arguments), 427, 438, 469, 512 and 527 (early exits and the volatile or missing symbol skips).
10 of the 17 programs did not get past the preheader or write-set gates (`missed`). The late pass (ssa:licm_global_load) declined most probes: a rotated loop with a guard jump has no accepted preheader, so most programs were do-while. LOAD_POSTINC redefining a pointer seen by `glh_single_def_of`, and `-minline-atomics`, were not tried.
Atomic reads (10) were not tried. Purity inference (`tcc_ir_get_func_purity`), with weak or indirect callees, was not reviewed.

## `licm_run`

- hash: ed1cd40b22
- status: draft
- report: licm-hoist-index-ignores-insert-above-preheader.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For each natural loop (back edge to a dominating header) with a dominating unique preheader (or the entry block), clones the loop's invariant pure instructions (and, late, stable loads and the product of an MLA) in front of the preheader's jump, NOPs the originals, and returns the loops re-detected if anything moved.

**Needs.**
1. The loop body is the whole natural loop: no path from the header back to it misses a block (multi-latch loops).
2. The preheader dominates the header, runs only on the way into the loop, and its insert position is not a branch target; at the entry block the back edges are the only other way in.
3. The moved instruction is the one `is_invariant[ii]` was proved for: its position after earlier insertions is right (`ii + shift`).
4. The destination has one def in the loop, none outside, is not a PARAM, and is not an address-taken variable that the loop may clobber.
5. Every source is constant, an unchanged value (single invariant in-loop def, or no in-loop def and not clobberable if address-taken), or a slot read the loop provably does not write or leak.
6. The op cannot fault or have effects (ADD..ROR, ASSIGN, LEA, plain-register LOAD), or it is a stable load.
7. Speculating onto a zero-trip path (block does not dominate the exits) only when pure, and every in-loop source was itself hoisted (`se->hoisted`).
8. A stable load: not volatile, loop writes no memory (calls, asm, stores, block copies, address-taken VAR defs), one latch, no inner cycle, its block dominates latch and every exit, preheader does not end in the zero-trip JUMPIF.
9. SWITCH_TABLE absent (targets are not renumbered).
10. A hoisted instruction takes no label or jump target with it (`licm_move_jump_target_off_nop`).
11. The CFG indices stay right for the next loop of the same function after insertions.

**Checked by.**
1. licm.c 2525-2535: a second latch counts as an outside predecessor of the header, so preheader = -1 and the loop is skipped (accident, not a test of the body; ml1.c, ml4.c: never hoisted).
2. 2546 (dominates), 2554-2562 (entry header: no outside pred), 2640-2642 and 2945 (JUMPIF), 2893-2906 (insert_pos targeted).
3. NOTHING. `body_shift` (2957, 3059-3061) counts only insertions at or before the instruction; an insertion above it (preheader between loop blocks) is not counted. Report: licm-hoist-index-ignores-insert-above-preheader.md.
4. 2729-2766 (def_count, PARAM, def_totals, addr-taken plus LICM_LOOP_MAY_CLOBBER).
5. 2783-2790 (has_deref, licm_slot_read_is_invariant), 2809-2829. At hoist time the sources are not looked at again (see 3).
6. 2716 (licm_q_is_speculatable), 2717 (stable-load gate).
7. 2988-3004, 3009-3021.
8. 2622-2677, 2985-2987, licm_q_is_stable_load 2277, licm_loop_may_clobber 744.
9. 2466-2468.
10. 3066 (licm_move_jump_target_off_nop). Known report: licm-hoist-moves-label.md for `goto *p`.
11. 3141-3148, only for blocks at or after insert_pos; is_invariant and chain_ok are cleared per loop 3130-3134.

**Tried.**
- 1: ml1-ml4.c: two `continue` latches, while and do-while, invariant products of a variable written on the other latch's path: never hoisted, same output.
- 2: en1.c: loop at the function entry with an outer `goto top`, nested loop, `while (n--)` entry loop: same. sh1.c, sh2.c: preheader in the middle of the loop: same (no harm without budget or a second invariant).
- 8: st1.c (struct copy, asm memory clobber, memcpy and a store in the loop), st2.c (zero-trip loops with a null pointer, early break before the load): same.
- 3: sh6.c, sh7.c: hit (the report).

**Open.**
- The `late` run was reached by -O2 programs only through the common shapes; the MLA-split loop (3082-3125) has the same stale `body_shift` as the main loop and was not run separately.
- tcc_ir_hoist_invariant_global_loads (402-...) and the helpers licm_slot_addr_escapes, licm_loop_writes_frame, licm_late_register_cost, licm_feeds_from_invariant_chain were not reviewed.
- x86_64-only code (licm_x86_var_read) not run: the judge builds ARM.
- Whether the uncounted-insertion bug can pick an instruction worse than a slot read (e.g. one with an effect) was not explored; the gates on q (speculatable op) limit it to pure ops.

## `tcc_ir_hoist_invariant_field_ptr_loads`

- hash: e2a803378a
- status: draft
- report: licm-field-ptr-hoists-over-pointer-change.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For each natural loop, moves loads `*(root+off)` (Form A LOAD_INDEXED, Form B deref operands) whose root is invariant and which nothing in the loop may write, into a preheader (behind a guard copy of the header test when needed), replacing the reads with one vreg.

**Needs.**
1. The address (root+off) has the same value on every trip, including the first (the root's defs/uses chain must not change meaning between entry and later trips).
2. No instruction in the loop writes the bytes (stores, calls, block copies, asm, variable-index stores, other-root stores).
3. The load is executed on every trip (or after the header test, with a guard copy), so the speculative load cannot fault where the source did not.
4. All reads of one location have the same type, width and signedness.
5. Moved Form A def is the vreg's only def; Form A dest is replaced consistently.
6. Preheader insertion is safe: single fall-through entry, no switch/ijump, no VLA, no volatile.
7. Alias facts (exclusive params, 6.5p7 class marks) are true of the source.
8. Indices of later loops and the jump targets stay right after insertion/NOP.

**Checked by.**
1. Only partly: fph_strip_ex 1315-1357 (no defs in loop, or single def followed) -- NOT the def-before-use order: BUG, see report. PARAM roots without address-taken test (1319) found safe: stores through &p are caught as different-root stores.
2. fph_note_write / fph_note_write_placed (licm.c 1437-1519, 1522-1585), 1998.
3. fph_exec_check (1671-1805), lines 1759-1800; 2010.
4. fph_note_read_type, 1922, 1972.
5. glh_single_def_of, 1901.
6. 1848-1867, fph_exec_check 1683-1711.
7. tcc_ir_yf_alias_*, fph_yf_excl (1458-1462, 1510-1514): not reviewed in depth; 6.5p7 mark by irop_access_alias_ptr (1923, 1973, 1537).
8. glh_shift_after 2026, 2116; licm_move_jump_target_off_nop 2113.

**Tried.**
- 1: `p = b + 2` after the use in the loop, conditional `p = b + 1`, local q chain: HIT (out/c1.c, out/b1.c).
- 1: `p = p + 1` (def uses itself: fph_strip_ex recurses to a vreg with one def, depth cap), p reachable via `&p` and written by `*pp = other` or call: same (out/c1.c h, out/a2.c, out/d2.c f).
- 2: char store to byte 3 of the int field, variable-index char store, other-root alias store, store in the outer loop of a nested loop, store in a conditional branch, loads of two types: same (out/c2.c, out/d1.c).
- 3: break before the read, read only on some paths, `continue`: same (out/d2.c). A fault from speculation was not observed (needs an invalid pointer that traps).
- 4: signed/unsigned read of one byte field: same (out/d1.c f).
- 5, 6, 8: only incidentally covered by the above (nested loops, rotated loops).

**Open.**
- Speculative-load faults before a noreturn call/exit in the loop (exiting blocks with no successors are not in must_pass): not tried, cannot be observed on this host.
- Exclusive-parameter facts (yf alias, lines 1376-1423, 1454-1464, 1504-1514): not exercised (judge programs have no yasc annotations).
- Form A (LOAD_INDEXED standalone) only reached in d1.c/c2.c; lines 1889-1895, 1899, 1902, 1906 (reject branches) never ran.
- Same-root stores to a different offset with pointer-typed marks (6.5p7 early return at 1537) rely on strict aliasing; not attacked.

## `fph_exec_check`

- hash: b9b86a9e69
- status: draft
- report: licm-field-ptr-asm-goto-backedge-outside-range.md, licm-field-ptr-asm-goto-in-preheader.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: fact

**Says.**  Of the candidate field loads of one loop (`locs`), keeps only those the source performs on the first trip before the loop can
leave or come round (a read in a block that dominates every exiting block and latch of the natural loop), or behind a copy of the
header's bare `CMP; JUMPIF` (`*need_guard`, `g`) when the read misses only the header's exit; it kills the others and drops reads outside
the natural loop from `occ`.

**Needs.**
1. The CFG has every edge control can take: JUMP/JUMPIF, switch table entries, `asm goto` targets, `goto *p` (all labels), no fall-through after a noreturn call or TRAP.
2. The header block starts at `header_idx`, and the only way into the loop from outside is the fall-through from the block in front (`pb`): no jump, `asm goto` or switch lands on the header or in the body from outside, and `pb` has no second edge to the header. The insertion point (in front of the header) then runs on every entry.
3. Every other predecessor of the header is dominated by it (back edges), so `in_loop` is a natural loop with one entry.
4. Every block of that natural loop lies in `[start_idx, end_idx]`, the only range where the caller looks for writes (and rewrites).
5. `must_pass` holds every block that leaves the loop or closes it (exits, latches, exits to a return, to a noreturn call, to an `asm goto` target).
6. A candidate read in block `cb`: `cb` dominates all `must_pass` blocks (level 2), or all but the header (level 1), so the load runs on the first trip before any exit or latch; the read is in the loop and not inside the exit region.
7. Level 1 only if the header is nothing but `CMP; JUMPIF` with exactly one edge out of the loop, the CMP operands can be read twice with the same value (no memory access of their own, not volatile), the copy's condition (inverted if the exit is the fall-through) sends the first trip to the same exit.
8. A cycle inside the loop that may spin without reaching the read: then only reads in the header qualify.
9. Reads in the natural loop that are rewritten and the Form A load that is moved are in the loop; reads outside it are left as they are.
10. Nothing in the loop leaves it in a way the CFG does not show (a call that does not return, longjmp): the loop writes nothing that is not scanned, and calls end every candidate.

**Checked by.**
1. source/ir/cfg.c: tcc_ir_cfg_build / cfg_build_edges, lines 87-93 (asm goto), 94-120 (switch), 121-124 (IJUMP to all labels), 125-127 (noreturn, TRAP). The switch default edge is not added there: the default goes through a JUMPIF in front of the table (not shown to be always so).
2. licm.c 1686-1703 (fall-through, JUMP/JUMPIF in `pb`, other preds) and the caller's scan 1851-1866 (JUMP, JUMPIF, SWITCH_TABLE, IJUMP from outside the range). Does NOT hold for an `asm goto` that ends `pb` and names the header: licm-field-ptr-asm-goto-in-preheader.md.
3. licm.c 1696-1701 (every pred but `pb` dominated by `hb`) and 1702-1703 (`pb` not in the loop).
4. NOTHING. `in_loop` (1713-1742) is built from the CFG alone; the caller's write scan stops at `end_idx` (1995-1997). licm-field-ptr-asm-goto-backedge-outside-range.md.
5. licm.c 1719-1729 (latches), 1744-1756 (edges out of `in_loop`); a block with no successor (return, noreturn, TRAP) is never in `in_loop`, so the edge to it counts as an exit.
6. licm.c 1771-1791 (`tcc_ir_cfg_dominates(cfg, cb, b)` for each must_pass block; level 2 `all`, level 1 `but_header && guard_ok`); 1764-1769 (reads outside the loop dropped, Form A outside kills).
7. licm.c fph_header_is_bare_test 1620-1661 (one CMP, JUMPIF, one exit edge, `invert_condition`), fph_guard_operand_ok 1605-1616, fph_emit_guard 1810-1830.
8. licm.c 1743-1756 (`inner_cycle` from a back edge `sb != hb` with `dominates(sb, b)`) and 1777-1778.
9. licm.c 1764-1769.
10. licm.c fph_note_write 1446-1468 (every non-CONST call kills all candidates, so a call that does not return never sits in front of a hoisted read), 1475-1490 (asm and other hazards kill all).

**Tried.**
- 4: `out/asmgoto_backedge.c`, `out/a2.c`, `out/a4.c`, `out/a5.c`: a store in a block past the last backward jump, closed by an `asm goto` to the header: hit (report).
- 2: `out/asmgoto_preheader.c`, `out/b1.c`: `asm goto` ending the block in front of the loop, `do` and `while`: hit (report).
- 2: `out/b3.c`: `if (k) asm goto(...)` jumping to a label in the middle of the loop: same; the trace says `hb = -1` (1696-1701), 27 of 99 lines ran.
- 8: `out/a3.c`: the `asm goto` from outside the range to a label inside the body: same; `inner_cycle` made only header reads count (1777), so nothing was hoisted.
- 6: `out/c1.c`: `continue` before the read, a read in one `case`, a `return` on a null pointer in front of the read of a `do` loop, each with a pointer to an unmapped address on the path that does not read: same. The first two are not hoisted, the third is hoisted behind a copy of the null test. A fault on a hoisted load is the only way to see a wrong speculation; "same" here is attacked, not guarded.
- 7, 10: not attacked beyond the above.

**Open.**
- The whole function (1671-1805) and its helpers were read; the coverage of the judged programs was 77 of 99 lines at best (not reached: the `hb = -1` exits except 1696-1701, the kill reasons at 1795).
- Speculation that only a fault shows (a hoisted load of an invalid pointer on a path the source never takes) was not produced by any program; `inner_cycle` ignores irreducible cycles, which matters only for loops that do not end.
- The float case of the guard (`invert_condition` on a NaN compare) cannot occur with soft-float, where the compare is a call and the header is not bare; not tried with a float ABI.
- The switch default edge (cfg.c 94-120) was taken on trust.
- Both reports have the same cheap fix at the caller (INLINE_ASM targets in the entry scan 1856-1866); `fph_exec_check` alone would need two tests (blocks inside the range; `pb` not ending in an `asm goto`).

## `licm_loop_writes_frame`

- hash: 5f3adc45cb
- status: draft
- report: licm-slot-read-ignores-static-chain.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when some instruction of a block marked `in_loop` writes memory that could land on an
arbitrary frame slot (a block copy, inline asm, an asm output, a VLA, or a destination that is an
anonymous stack slot), 0 otherwise; the 0 is what lets `licm_slot_read_is_invariant` call a slot read
invariant.

**Needs.**
1. Every instruction of the loop is visited: `in_loop` holds the whole natural loop and each block's
   `[start_idx,end_idx)` is its whole instruction range.
2. Every write of a frame slot is either a destination operand or one of the four ops of the switch.
3. A destination `STACKOFF` with `vreg >= 0` (a named local's or a parameter's own slot) cannot overlap
   an anonymous slot.
4. A write through a pointer that reaches the slot is the other half's business: it must be refused by
   `licm_slot_addr_escapes`.

**Checked by.**
1. `licm.c: licm_run` — the mask is a flood fill from the header and its latch, and a loop whose header
   has two predecessors outside the mask is skipped (`preheader < 0 && !entry_header`), so a mask that
   reaches this function covers the loop.  Not re-checked here: NOTHING.
2. 1083-1090 for the four ops; 1091-1096 for destinations.  Dest-less writers of a frame slot
   (`CALLARG_STACK`, `INIT_CHAIN_SLOT`) are NOT tested: NOTHING (the static chain is the open report;
   `CALLARG_STACK` writes the outgoing argument area, which the frame layout keeps apart from locals).
3. NOTHING — taken from the frame layout (`ir_opt_stack_slot_range_for_offset`, `frame_objs`).
4. `licm.c: licm_slot_addr_escapes` (the address must be materialised by an out-of-loop `LEA` whose every
   read is an argument of an out-of-loop non-capturing mem* helper).

**Tried.**  No program reached it: every candidate read `licm_is_direct_slot_read` accepts has
`vreg == -1`, and in the eight programs dumped at -O2 (`out/p1.c` … `out/p8.c`) no anonymous slot is read
inside a loop, so `licm_slot_read_is_invariant` never asked.  `DIR/judge` answered `coverage: unknown`
for every program (no instrumented compiler in this environment), so the per-function line counts could
not be read; `TCC_LICM_FPH_TRACE=1` and `-dump-ir-passes=all` were used instead.  `out/p3.c` and
`out/p4.c` write one byte of a pointer field in the loop — the write is a `STORE` through a base that
strips to the read's root, so it is placed and kills.

**Open.**  Whether a loop can hold an anonymous-slot read at all at ssa:licm time (a spilled compiler
temp), and then whether a `CALLARG_STACK` in that loop can reach it.

## `licm_slot_read_is_invariant`

- hash: c25cdf49bb
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the loop cannot write the anonymous slot `slot`: either no write in the loop can land on
the frame at all (`licm_loop_writes_frame`), or the slot's address never escapes
(`licm_slot_addr_escapes`); the answer is memoised per (offset, btype).

**Needs.**
1. The memo belongs to one loop: `writes_frame` and the (offset, btype) verdicts are computed with that
   loop's `in_loop`.
2. The verdict depends on nothing but the slot's range, so (offset, btype) is a sufficient key.
3. The slot's width comes from its btype, and a slot read has the btype of the access.

**Checked by.**
1. `licm.c: tcc_ir_opt_licm` (2678-2682: `LicmSlotCtx slot_ctx` is declared and cleared per loop).
2. `licm.c: licm_slot_addr_escapes` 960-962 and 985-988 — the scan is over the whole function and uses
   only `irop_get_stack_offset`, `irop_get_btype` and `irop_is_llocal` of the slot; `licm_loop_writes_frame`
   takes no operand at all.  1124-1126.
3. Same lines; 1125 and 1131 store `(signed char)bt`, fine for the IR's btypes.

**Tried.**  Same as `licm_loop_writes_frame`: not reached (see its Tried).  Read the code path for the
memo instead: the cache cannot hand a verdict from one loop to another, and a slot with the same offset
and btype has the same range.

**Open.**  Nothing.

## `ssa_opt_licm_global_load`

- hash: b2940f8365
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Detects the loops of the (already rotated) function and runs
`tcc_ir_hoist_invariant_global_loads` on them once more, unless the pass is disabled; returns the number
of reads rewritten.

**Needs.**  None beyond the types: it is a driver.  The conditions of the rewrite (preheader immediately
before the header, no entry edge from outside, no VLA, no unplaceable write, the loaded symbol neither
weak nor volatile nor written) are all tested by `tcc_ir_hoist_invariant_global_loads`, which is not in
this group.

**Checked by.**  `tcc_ir_opt_pass_disabled` at 1149; `tcc_ir_detect_loops` at 1151-1153; 1155-1156.
The open reports `licm-global-load-*.md` name that callee, not this wrapper.

**Tried.**  No program: nothing here to attack.

**Open.**  Nothing.

## `fph_trace`

- hash: 57d2ab3c86
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when `TCC_LICM_FPH_TRACE` is set in the environment, computed once.

**Needs.**  none beyond the types.

**Checked by.**  1242-1245.

**Tried.**  No program.

**Open.**  Nothing.

## `fph_note_read_type`

- hash: 7a6495feca
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Clears a candidate (`alive = 0`) when a second read of its location does not load the same
value: a different btype or a different extension.

**Needs.**
1. Two reads of one (root, offset) that differ in width or in signedness load different values, so the
   candidate must die.
2. Nothing else about a read can make its value differ: the location is fixed by the key (root, offset)
   the caller built.

**Checked by.**  1: 1260.  2: `licm.c: tcc_ir_hoist_invariant_field_ptr_loads` 1907-1911 and 1943-1947
(the key is `root` and `off` only).

**Tried.**  No program aimed at it; `out/p8.c` runs it once with a single read.

**Open.**  Nothing.

## `fph_loop_def`

- hash: 728be07f7b
- status: draft
- report: licm-field-ptr-asm-goto-backedge-outside-range.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Counts the definitions of vreg `vr` inside the loop's certain range (at most two, and the
index of the last one found), skipping a store *through* `vr`.

**Needs.**
1. Every definition of `vr` that the loop executes lies in `loop->body_instrs` and in
   `[loop->start_idx, loop->end_idx]`.
2. A destination that is an lvalue is a store through the pointer, not a definition of the vreg.
3. No other instruction writes `vr` without naming it as a destination (an op that updates a source).
4. `real` (vreg type and position bits as they stand) decides between the masked and the decoded
   comparison.

**Checked by.**
1. 1274-1278 only.  A loop block past the loop's last jump is not counted: NOTHING (the open report; it
   takes an `asm goto`, because a plain jump from outside the range back into it makes
   `tcc_ir_hoist_invariant_field_ptr_loads` refuse the loop).
2. 1284-1285.
3. NOTHING.  `LOAD_POSTINC`/`STORE_POSTINC` write their pointer source back and are not counted; they are
   only created by `ra:regalloc_post` (`regalloc_post.c:1853`), after this pass.
4. 1272 and 1282 (`IR_SLOT_HOLDS`).

**Tried.**  `out/p1.c` (a loop that assigns the base pointer `q = b`): the assignment is a `LOAD` into
the vreg, `fph_loop_def` returns 1 and `fph_strip_ex` refuses the chain.  `out/p6.c` and `out/p8.c`: the
base has no definition in the loop and the count is 0.  `out/p2.c`, `out/p5.c`: every read-modify-write
of a field becomes a `STORE` whose destination is the deref, so 1284-1285 skips it and the count stays 0.

**Open.**  1284-1285 also skips a definition written in place into a variable's own slot (a `STACKOFF`
lvalue destination carrying the vreg).  At this point of the pipeline scalars live in vregs
(`V0 <-- P1 [LOAD]` in every dump), so no program was found where such a slot-resident variable is a
root; whether one exists is not settled.

## `fph_value_vreg`

- hash: 5093fb76b9
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The vreg an operand names as a value — a `VREG`, or a local's own slot read in place — or -1.

**Needs.**  none beyond the types: -1 is always the safe answer, and it is what
`irop_is_vreg_value` gives for a deref through a pointer, a frame address, a symbol and a constant.

**Checked by.**  1300-1302.

**Tried.**  No program.

**Open.**  Nothing.

## `fph_strip_ex`

- hash: 8e32d0529f
- status: draft
- report: licm-field-ptr-hoists-over-pointer-change.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Resolves an address vreg to (root, constant offset) — a `PARAM`, a `TEMP`, or a `VAR` whose
address is never taken and which has no definition in the loop, followed through single in-loop
`ASSIGN` and `ADD`/`SUB`-constant definitions — or 0.

**Needs.**
1. A vreg with no definition counted by `fph_loop_def` keeps its entry value for the whole loop.
2. A `VAR` root cannot be written through a pointer.
3. A `PARAM` root cannot be written through a pointer.
4. The one in-loop definition the chain follows is defined before every use of the address in the loop.
5. The immediate of the `ADD`/`SUB` is the whole displacement of the address.
6. The source of an `ASSIGN` in the chain is a value, not a load from memory.
7. Running out of depth is safe.

**Checked by.**
1. `licm.c: fph_loop_def` — see its Needs 1 (NOTHING for the range).
2. `licm.c: vreg_addr_taken_anywhere` (72-101), called at 1320.
3. NOTHING here.  It holds only because every write of a parameter's slot is either a `STORE` whose base
   strips to a different root (`fph_note_write_placed`: a different root kills), a call (kills every
   candidate while `ya == NULL`), or an op with a frame-slot destination (kills all).
4. NOTHING (the open report).
5. 1343-1356 test tag `IMM32`, `!irop_is_sym` and `!is_lval` only.  A barrel-shift annotation on the
   immediate operand, a side table keyed by `orig_index`, is not consulted: NOTHING.
6. `licm.c: fph_value_vreg` (1333, 1343, 1346, 1349).
7. 1312-1313.

**Tried.**  `out/p1.c`: the chain's definition is a `LOAD` (`q = b`), so 1331-1358 returns 0 and the
read is not a candidate.  `out/p3.c`: the write's base is a local copy of the parameter, which strips to
itself — a different root from the read's — and kills.  `out/p6.c` and `out/p8.c`: root `P0`, offset 8
and 0, hoisted correctly (judged `same`).  `out/p2.c`, `out/p5.c`: bases `T3 = P0 + 4`, `T7 = P0 + 8`,
`T15 = P0 + 12`, `T19 = P0 + 20` resolve as expected and no candidate survives.

**Open.**  Needs 5: whether an immediate operand of an `ADD` can carry a shift at this point.

## `fph_kill_all`

- hash: b2eb474abb
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Clears every candidate still alive (and logs it under the trace).

**Needs.**  none beyond the types: clearing is always safe.

**Checked by.**  1363-1369.

**Tried.**  No program aimed at it.

**Open.**  Nothing.

## `fph_yf_excl`

- hash: 944420c687
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 + k when every value of the candidate's root derives from exclusive parameter k, else 0.

**Needs.**  none beyond the types: 0 is the safe answer, and it is what `ya == NULL` gives.

**Checked by.**  1383.

**Tried.**  No program: `tcc_ir_yf_alias_new` returns NULL unless `ir->yf_nb_excl` or `ir->yf_calls` is
set, and both need `strict_lifetime` (`lifetime.c:183-186`, `frontend/gen/builtin/call.c:1594`), which
only the yasc dialect turns on; `DIR/judge` compiles plain C.

**Open.**  Nothing.

## `fph_yf_call_args`

- hash: c713975a61
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Collects, scanning back from a call to its own earlier call with the same id, the vregs of
the pointer arguments whose parameter may write (at most `FPH_YF_ARGS`, or -1 when there are more).

**Needs.**
1. Every argument of the call that may write through a pointer is in `w[]`.
2. The scan stops at the call's own arguments and not earlier.
3. More arguments than `FPH_YF_ARGS` must be reported, not truncated.

**Checked by.**
1. 1412-1417 for an argument that is a vreg value and whose parameter is not no-escape.  An argument
   that is not a vreg value — `&x` (a frame address) or a pointer loaded in place out of memory — is
   *skipped* (1414-1415) instead of being counted as writing: NOTHING.  The comment's claim that a value
   loaded from memory cannot derive from a root does not cover an address form, which names the root's
   own slot.
2. 1401-1403 (an earlier call with the same id ends the scan).
3. 1418-1419.

**Tried.**  No program can: the function is only called from `fph_note_write` under `ya != NULL`, which
plain C never has (see `fph_yf_excl`).

**Open.**  Needs 1.  With `-fyasc-facts` a loop that calls `f(&p, ...)` or `f(*pp, ...)` while reading
through `p` would be the program; not judgeable here.

## `fph_yf_call_writes`

- hash: 2b253a69c4
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the call may write what exclusive parameter `excl` reaches: always when the argument
list overflowed, otherwise when one collected argument may derive from it.

**Needs.**  `w[]` holds every writing argument (`fph_yf_call_args`'s Needs 1) and `tcc_ir_yf_alias_may`
is right; -1 and an unknown vreg both answer 1, which is safe.

**Checked by.**  1429-1434; `ir/lifetime.c: tcc_ir_yf_alias_may` (831-835).

**Tried.**  No program (unreachable, see `fph_yf_excl`).

**Open.**  Nothing.

## `fph_guard_operand_ok`

- hash: 80e7c8e445
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when a `CMP` operand may be read a second time by the guard copy: a non-lvalue immediate, a
non-lvalue vreg, or a named local's own slot that is not volatile.

**Needs.**
1. Nothing writes the operand between the copy and the original `CMP`.
2. A local's slot read twice yields the same value.

**Checked by.**
1. `licm.c: fph_header_is_bare_test` 1624-1632 — the header block holds nothing but the `CMP` and the
   `JUMPIF`, and the copy is emitted at the header's start, so only the `JUMPIF` lies between them.
2. 1614-1615 (`!tcc_ir_access_is_volatile`, `!tcc_ir_operand_names_volatile_var`).

**Tried.**  `out/p8.c`: the guard copy `CMP V1,P2; JMP to 16 if ">=S"` is emitted with `V1` a plain vreg
and `P2` a parameter; judged `same`.

**Open.**  Nothing.

## `fph_header_is_bare_test`

- hash: bcd1d0aa17
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the header block is nothing but `CMP; JUMPIF` with exactly one edge leaving the loop,
and fills in the exit index and the condition of the guard copy.

**Needs.**
1. The header's instructions are one `CMP` and one `JUMPIF`, in that order.
2. Exactly one of the `JUMPIF`'s two successors is outside the loop.
3. The `CMP` is not volatile and both operands may be read again.
4. The exit index and the condition are in range.
5. The loop cannot be entered at the header by a way the CFG does not list.

**Checked by.**  1: 1624-1638.  2: 1645-1660 (with `invert_condition` at 1657).  3: 1637-1640.  4: 1633 and
1643.  5: NOTHING — a label whose address is taken, or an `asm goto` target, in the header is not an
edge of the CFG; `fph_exec_check` only looks at `preds[]`.

**Tried.**  `out/p8.c` (guard emitted, judged `same`).  `out/p7.c`: three loop shapes with an early
`break`/`continue` — the header holds two tests or a second latch, so 1629-1630 returns 0 and
`fph_exec_check` drops the candidates.  A hidden entry would only let the hoisted load run on a path
where the loop body does not, which is observable only as a fault; address 0 is mapped on the judge's
board (`mps2-an505`), so no program was written for it.

**Open.**  Needs 5, unobservable as a wrong value.

## `fph_emit_guard`

- hash: 0c38eb343f
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Inserts two instructions at the header — a copy of the header's `CMP` and a `JUMPIF` to the
loop exit — and returns 2, or -1/-2 when the insert failed.

**Needs.**
1. Every jump and switch-table entry that names an instruction at or after `at` is renumbered by both
   inserts, so `exit_idx` moves by 2 exactly when it is at or after `at`.
2. The copy carries the original's backend annotations and line.
3. The new exit is marked as a jump target.
4. A failed second insert leaves one inserted slot, which the caller must account for.

**Checked by.**  1: `loop_ir_mutate.c: insert_instr_at` (jump targets and `switch_tables` entries) and
1820.  2: 1814, 1822-1823.  3: 1827-1828.  4: `licm.c: tcc_ir_hoist_invariant_field_ptr_loads` 2024-2027
(`glh_shift_after(loops, li, insert_at, -ng - 1)`).

**Tried.**  `out/p8.c`: the copy lands at 6-7, the original test stays at 3-4, the back edge is
retargeted past the hoisted load; judged `same`.

**Open.**  Nothing.

status: draft
by: MiniMax-M4, 2026-12-04

## `ssa_opt_licm_field_ptr_load`

- hash: f86ee1ca61
- status: draft
- report: licm-field-ptr-asm-goto-backedge-outside-range.md, licm-field-ptr-asm-goto-in-preheader.md, licm-field-ptr-hoists-over-pointer-change.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Detects the loops of `ir` afresh and returns what `tcc_ir_hoist_invariant_field_ptr_loads` hoisted, unless the pass is switched off.

**Needs.**
1. `ir` is not NULL and `licm_field_ptr` is not disabled.
2. the loop set is the one the IR has *now* — nothing between detection and the hoist rewrites indices.
3. the loop set is freed exactly once, and the callee does not free it.
4. the callee's insertions renumber the loops still to be visited.
5. every condition of the callee: only a fall-through edge enters the header, every candidate field is written by no store the loop can place, and every trip reads the candidate.

**Checked by.**
1. licm.c:2129.
2. licm.c:2131 (detection is inside this function, not a set handed in).
3. licm.c:2137; the callee only reads `loops` and calls `glh_shift_after`.
4. licm.c: `glh_shift_after` at 2116 and 2026.
5. licm.c: `tcc_ir_hoist_invariant_field_ptr_loads` — the three reports on the report line are exactly the three conditions it leaves open (`asm goto` outside the range, `asm goto` in the preheader, a base whose in-loop def does not dominate the read).

**Tried.**  `out/p15_field_ptr.c`: a loop reading `*p->ptr` while writing `p->n` (same root, disjoint offset — the candidate must survive) and one writing `q->ptr` with `q == p` (different root — the candidate must die).  Judged **same** at every level; the dump shows no hoisted `LOAD_INDEXED` in the second loop.

**Open.**  The callee's `-fyasc-facts` branch (`fph_yf_excl`, licm.c:1381) keeps a candidate alive over a store through another pointer; it is not reachable from plain C and was not looked at.  The anon-union report (`anon-union-member-not-marked-union.md`) is not on this line because it names no function of the group.

## `licm_note_mentions`

- hash: f1bd88abe0
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  For every instruction of the loop's blocks, adds one to `inv_mentions` of each loop-written vreg it names when the instruction is invariant, and sets `other_mention` when it is not.

**Needs.**
1. it runs before the first insertion, so `is_invariant[ii]` and the CFG both index pre-insertion positions.
2. `defs` holds only vregs written in this loop.
3. every operand word that names a vreg is a mention, the destination included.
4. a vreg named twice by one instruction is counted once (deliberate: `x + x` is one reader).
5. its answer only feeds profitability: a wrong count can add or drop a hoist of a *pure* op, never of a trapping one.

**Checked by.**
1. licm.c:2912, and the comment at 2908-2911.
2. licm.c:2575-2589 (the table is rebuilt per natural loop).
3. licm.c:2167 (`IROP_VREG_BITS` over every operand word from `tcc_ir_quad_operand_words`).
4. licm.c:2168-2170.
5. licm.c:2996-3003 — the gate that `chain_ok` relaxes still demands `licm_q_is_speculatable`.

**Tried.**  `out/p06_mla_split.c`, `out/p10_mla_split_cost0.c`: chains of two invariant ops in a rotated loop whose body does not dominate the exits.  Judged **same**; the dump shows `ssa:licm` hoisting the producer.

**Open.**  Nothing.  The dedup compares raw vreg bits, so two operands of one instruction that share bits but mean different things would be counted once; no such operand form is known.

## `licm_all_uses_invariant`

- hash: 44dd38d1c4
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the loop's only mentions of `vr` are invariant instructions and there is more than one of them — the definition plus at least one reader.

**Needs.**
1. `defs` has an entry for `vr` (a vreg the loop does not write is nobody's producer).
2. no variant instruction mentions it.
3. at least one invariant instruction besides the definition mentions it.
4. readers outside the loop do not matter, because the hoisted definition dominates them.

**Checked by.**
1. licm.c:2187 (`licm_vt_find` returns NULL for `vr <= 0`).
2. licm.c:2188 (`!e->other_mention`).
3. licm.c:2188 (`inv_mentions > 1`).
4. licm.c:3006-3022 — a consumer whose in-loop-defined source was *not* hoisted is kept in the loop, so a chain never leaves half-way.

**Tried.**  `out/p06_mla_split.c`, `out/p10_mla_split_cost0.c`.  Judged **same**.

**Open.**  Nothing.

## `licm_feeds_from_invariant_chain`

- hash: c99e629da7
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when one of the instruction's sources is a vreg with one definition in the loop, one use, and that definition is invariant — the producer leaves with it.

**Needs.**
1. `is_invariant` is indexed by pre-insertion positions when it is asked.
2. the producer really is hoisted with it; otherwise the consumer must stay.
3. `use_count` counts `src1`/`src2` uses only, so a use in slot 3 is invisible to it.

**Checked by.**
1. licm.c:2920 (the whole chain block runs before the hoist loop).
2. licm.c:3010-3021 (`se && !se->hoisted` refuses the hoist).
3. licm.c:2596-2603; an instruction with a slot-3 use is an MLA or an indexed access, and neither is speculatable (2996), so it never reaches this gate.

**Tried.**  `out/p06_mla_split.c`, `out/p10_mla_split_cost0.c`.  Judged **same**.

**Open.**  Nothing.

## `licm_op_is_speculatable`

- hash: 22914b8599
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 for ADD, SUB, MUL, AND, OR, XOR, SHL, SHR, SAR, ROR, ASSIGN, LEA (and ZEXT on x86_64) — the ops that may run on a path that never ran them.

**Needs.**
1. none of them can fault, trap or write memory.
2. a source that names memory is filtered before the answer is used.
3. no op in the list ever has a memory destination (an ALU quad with an lvalue dest would be a per-trip store hoisted to one store).

**Checked by.**
1. the opcode list, licm.c:2238-2247: no DIV, no LOAD, no FP op, no store.
2. licm.c:2775-2791 — a dereference source is refused unless it is a slot read proved invariant.
3. NOTHING.  In the eight programs dumped every lvalue destination was a `STORE` (`grep 'DEREF.*<--' out/*.dump`), and `op_props.c:66-67` gives ASSIGN and LEA no memory hazard, but no line here or in the caller refuses an lvalue destination for an ALU opcode.

**Tried.**  `out/p18_div_not_speculated.c`: `a / b` under `if (c)` with `b == 0` and `c == 0` — a hoisted DIV would trap.  Judged **same** (no trap at any level).

**Open.**  Condition 3: which pass, if any, builds a read-modify-write quad with one of these opcodes.  The field-pointer pass speaks of "generic lval-destination write (RMW forms)" (licm.c:1477), so such quads exist; whether one can carry an ALU opcode was not established.

## `licm_is_plain_reg`

- hash: 33d25c1a6a
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 for an operand that is a vreg's own value: not memory named through it, not a slot, not a symbol, not a complex.

**Needs.**
1. tag VREG and `vreg >= 0`.
2. not an lvalue — and `is_lval` is the only lvalue form: `irop_op_is_lval` is the same bit (tccir_operand.c:2140-2146).
3. not a STACKOFF slot, not `IROP_NONE`, not a symbol, not complex.

**Checked by.**
1. licm.c:2257.
2. licm.c:2257 (`!o.is_lval`), tccir_operand.c:2140-2146.
3. licm.c:2257-2258.

**Tried.**  `out/p11_stable_loads.c` (loads through a parameter and through locals), `out/p12_stable_load_global_store.c`, `out/p13_stable_load_param_store.c`.  Judged **same**.

**Open.**  Nothing.  A "no" is always the safe answer, and every caller treats it as one.

## `licm_q_is_speculatable`

- hash: d34f8a3490
- status: draft
- report: licm-hoists-volatile-slot-read.md, licm-slot-read-ignores-static-chain.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  `licm_op_is_speculatable` for the opcode, plus `T <- P [LOAD]` with a plain-register destination and a plain-register source — the re-extension of a narrow parameter, which names no memory.

**Needs.**
1. the LOAD off a plain register is an extension, not a read.
2. an ALU op whose source is a slot read is admitted here; the memory it names must be proved unchanging by the caller.
3. the access is not volatile.

**Checked by.**
1. the ARM load mop dereferences only when `needs_deref` is set (arm-thumb-mem.c:149, 186); a non-lvalue vreg source is a register move.
2. licm.c:2783-2787 — `licm_slot_read_is_invariant` (frame unwritten and the slot's address does not escape, licm.c:954-1063).
3. NOTHING for the slot source of an ALU op: `licm_slot_read_is_invariant` looks at offsets, widths and escapes, never at volatility — that is `licm-hoists-volatile-slot-read.md`.  The static-chain hole in the escape test is `licm-slot-read-ignores-static-chain.md`.

**Tried.**  `out/p18_div_not_speculated.c` (a trapping op is not speculated), `out/p08_null_load.c` and `out/p09_null_load_indexed.c` (a pointer load under `if (c)` with `p == NULL` and `c == 0` is not speculated), `out/p17_addrtaken_var_store.c` (a local whose address is taken and which the loop writes through a pointer is not read once).  All judged **same**.

**Open.**  The two reports.  Nothing else: the LOAD branch itself is shape-only and its two operands are both checked.

## `licm_q_is_stable_load`

- hash: 75096140f5
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 for a LOAD through a register or a LOAD_INDEXED off a register whose destination is a non-64-bit plain register and whose access is not volatile — the loads the late run may move out of a loop that writes nothing.

**Needs.**
1. the loop writes no memory at all.
2. one latch and no inner cycle, so one trip round the loop is one path.
3. the preheader does not end in a zero-trip JUMPIF.
4. the load's block dominates the latch and every exiting block.
5. the loop has an exit.
6. the access is not volatile.
7. the destination is a plain register no wider than a word.
8. the address and index registers are invariant.

**Checked by.**
1. licm.c:2637 (`stable_mem` through `licm_loop_may_clobber`, which also counts a definition of an address-taken VAR, licm.c:761).
2. licm.c:2624-2637.
3. licm.c:2639-2642.
4. licm.c:2648-2676 (`load_blk_ok`) and licm.c:2977-2987.
5. licm.c:2986 (`has_exit`).
6. licm.c:2282 (`tcc_ir_instr_access_is_volatile`, which reads the base operand for LOAD_INDEXED).
7. licm.c:2282.
8. licm.c:2794-2829 (the invariance fixpoint).

**Tried.**  `out/p11_stable_loads.c`: four loops whose loads *are* hoisted (the dump shows `T3 <-- P0 LOAD_INDEXED #0` and `T2 <-- P0 LOAD_INDEXED #8` in the preheader) — word, `signed char`, `unsigned char` and indexed — judged **same**.  `out/p12_stable_load_global_store.c`, `out/p13_stable_load_param_store.c` (both parameters the same object), `out/p14_stable_load_call.c`: a store to a global, a store through another parameter, a call — no hoist, judged **same**.  `out/p16_addrtaken_var_def.c`, `out/p17_addrtaken_var_store.c`: the local is written in the loop, judged **same**.  `out/p04_stableload_ijmp_mid.c`: a computed `goto` into the middle of the body, judged **same**.

**Open.**  The scale operand of LOAD_INDEXED (slot 3) is not examined; it was an immediate in every dump.  Nothing else was found.

## `licm_mla_split_candidate`

- hash: 396d78eb98
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 for an MLA `D <- A * B + C` whose product is the same on every trip — A and B immediates or plain registers the loop does not define, or whose in-loop definitions were hoisted — with a plain 32-bit destination and accumulator.

**Needs.**
1. the product's sources are invariant for the whole loop.
2. destination and accumulator are plain registers no wider than a word.
3. the rewrite moves only `T <- A * B` and leaves `D <- T + C` where the MLA was.
4. no call in the loop (a callee could rewrite an address-taken source's home).
5. the register budget admits the extra value.
6. nothing keys on the MLA's `orig_index` afterwards: the hoisted MUL and the ADD left in the loop both carry it.

**Checked by.**
1. licm.c:2308-2314 — an immediate, or a plain register, and a vreg the loop defines only if `e->hoisted`.
2. licm.c:2303 and 2317.
3. licm.c:3099-3121 (`set_src1` to the new temp, `set_src2` to the accumulator, `op = ADD`).
4. licm.c:3082 (`late && !has_call`).
5. licm.c:3093.
6. NOTHING.  licm.c:3103 copies `q->orig_index` onto the inserted MUL and the MLA stays alive as an ADD.

**Tried.**  `out/p10_mla_split_cost0.c`: the split fires — the dump shows `T11 <-- P1 MUL P2` in the preheader and `T2 <-- T11 ADD T6` in the loop where `T2 <-- P1 MLA P2 + T6` was — and the output is the hosts' at every level (**same**).  `out/p06_mla_split.c`: the budget refuses the split (the sources have other readers), **same**.  `out/p01_mla_shift_accum.c`, `out/p05_mla_split_shift.c`: an accumulator defined by a shift never reaches this function — `ssa_gen_arm_fuse_mul_add_to_mla` refuses it (ssa_opt_arm.c:141-156), and `ir_gen_mla_fusion` refuses a memory-derived one (gens_fusion.c:292-295) — **same**.

**Open.**  Condition 6.  Today it is harmless: the only table written after `ra:licm` for these opcodes is `barrel_shifts` (`tcc_ir_barrel_shift_fusion`, regalloc.c:571), and codegen reads it for ADD/SUB/CMP/AND/OR/XOR only (codegen.c:5523, 5553, 5798), never for MUL; `ssa_gen_arm_fuse_mul_add_to_mla` also refuses to fuse an ADD that already carries one (ssa_opt_arm.c:163-166), so no annotation can exist at `ra:licm` time.  A later pass that annotates the ADD would annotate the MUL too.

## `licm_sole_reader_of_sources`

- hash: da642c69a8
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the instruction is the only one in the whole function that names each of its register sources, so hoisting it ends those sources at the preheader and adds no register across the loop.

**Needs.**
1. the scan covers the function, not the loop, so a reader after the loop refuses.
2. a destination counts as naming a vreg, so a second definition anywhere refuses.
3. slot 3 is scanned for indexed and MAC ops.
4. it relaxes a profitability gate only; safety is still `licm_q_is_speculatable`.

**Checked by.**
1. licm.c:2337 (`i < ir->next_instruction_index`).
2. licm.c:2345-2346 (the dest is the first of `ops[]`).
3. licm.c:2351-2352.
4. licm.c:2996-3002.

**Tried.**  `out/p10_mla_split_cost0.c`: `ssa:licm` moves `T1 <-- P1 MUL P2` to index 2, in front of the loop, although the body does not dominate the exits — the sole-reader path.  Judged **same**.

**Open.**  `ops[4]` (licm.c:2343) cannot hold an op with more than four operand words; no such op is known.

## `licm_late_register_cost`

- hash: a1003a3ae4
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 with the number of registers the hoist adds across the loop — 0 when it retires a source nobody else reads — and 0 when the late run must not hoist the instruction at all.

**Needs.**
1. the destination is a plain register no wider than a word.
2. every source is a plain register, except that a stable load's address register is taken as a register.
3. "a pure register definition does not keep its incoming value live": the destination of a speculatable op is not counted as a use of the source.
4. the same vreg on both sides is credited once.

**Checked by.**
1. licm.c:2367.
2. licm.c:2373-2378.
3. licm.c:2392-2395.
4. licm.c:2380-2381 and 2400-2402 (`credited`).

**Tried.**  `out/p10_mla_split_cost0.c` (cost 0 admits the MLA split), `out/p06_mla_split.c` (cost 1 and a full budget refuse it), `out/p11_stable_loads.c`.  All **same**.

**Open.**  Nothing: every use of the result is a budget comparison (licm.c:2970, 3093), so a wrong cost can only hoist or refuse a hoist, never change a value.

## `tcc_ir_opt_licm`

- hash: 5721b0cbe7
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Runs the non-late engine and returns the number of loops found, freeing the loop set.

**Needs.**  None beyond the types: `loops` may be NULL (2416) and is freed once (2417).  Nothing in the tree calls it.

**Checked by.**  licm.c:2416-2417.

**Tried.**  No program: nothing reaches it.

**Open.**  Nothing.

## `ssa_opt_licm`

- hash: f70be3bd6c
- status: draft
- report: licm-hoist-moves-label.md, licm-hoist-index-ignores-insert-above-preheader.md, licm-retarget-skips-inner-preheader.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The `ssa:licm` driver: runs the non-late engine, reports whether it produced a loop set, frees it.

**Needs.**
1. a non-NULL loop set means "something happened" — the engine re-detects the loops when it hoisted.
2. the loop set is freed exactly once.

**Checked by.**
1. licm.c:2426 against licm.c:3165-3168.
2. licm.c:2427.

**Tried.**  Every program of the round; the driver runs on all of them and the dumps show its hoists.  All judged **same**.

**Open.**  The three reports on the report line are faults of `licm_run`, which this driver only enters: a label carried along with a hoisted instruction, a hoist read at a shifted index when the preheader lies between two loop blocks, and an outer loop's entry jump that skips an inner loop's preheader.

## `tcc_ir_opt_licm_ex`

- hash: b231f2667e
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Returns `licm_run(ir, 0)`.

**Needs.**  None beyond the types.

**Checked by.**  licm.c:3175.

**Tried.**  No program of its own; `ssa_opt_licm` and `tcc_ir_opt_licm` call it.

**Open.**  Nothing.

## `ssa_opt_licm_late`

- hash: 83bff6a684
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Runs the late engine and returns how many instructions it added to the IR.

**Needs.**
1. `ir` is not NULL.
2. the count is insertions, not a net change: a hoisted instruction is cloned and its original becomes a NOP, so an MLA split counts 1.
3. the loop set is freed.

**Checked by.**
1. licm.c:3180.
2. licm.c:3182 and 3185 against licm.c:3048-3065.
3. licm.c:3184.

**Tried.**  `out/p10_mla_split_cost0.c` (one insertion), `out/p11_stable_loads.c`.  Judged **same**.

**Open.**  Nothing.

## `loop_contains_vla`

- hash: d83ac7385a
- status: draft
- report: licm-global-load-asm-goto-backedge-outside-range.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when any instruction of the detected loop's `body_instrs` list is a `VLA_ALLOC`, else 0; both pattern-based hoists (global loads, field-pointer loads) skip the loop when it is 1.

**Needs.**
1. Every `VLA_ALLOC` of the natural loop is in `body_instrs` (the list is `[header_idx, end_idx]`, widened for forward jumps only).
2. Each caller refuses the loop when this returns 1.

**Checked by.**
1. NOTHING. `licm.c:43-48` reads the list and nothing else; a block past the last backward `JUMP` that an `asm goto` leads back to the header is not in it.
2. `licm.c:438`, `licm.c:1867` (`if (bad || loop_contains_vla(ir, loop)) continue;`).

**Tried.**  1: `out/vla30_ag_glh.c`, `vla30_ag_glh2.c`, `vla30_ag_cond1.c`, `vla30_ag_cond2.c` have a second latch made of an `asm goto` past `end_idx`; lines 43-54 ran and returned 0 (rightly: there is no VLA). They hit, but through the store the write scan missed (see `glh_writes_sym`), which is the reported bug. No program was designed in which a VLA past the range makes the hoist wrong.

**Open.**  A VLA in the block past the last backward jump: the call that sizes it is in the range, the `VLA_ALLOC` is not. Whether hoisting that call (or a load) is then wrong was not worked out.

## `vreg_addr_taken_anywhere`

- hash: 4c1c16da25
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when the vreg carries the front end's addrtaken flag, or some instruction has a source operand `&x` (`STACKOFF`, `is_lval == 0`) naming it.

**Needs.**
1. `&x` and capture by a nested function set the flag the front end wrote.
2. Every other way to name the slot's address is a source operand (`STACKOFF`, not lval) of src1, src2 or MLA's accumulator.
3. A destination operand never names an address.

**Checked by.**
1. `licm.c:78`.
2. `licm.c:87-96`; that these are all the sources of every op: NOTHING in this file (FMA/SMLA fourth words are not read; they hold floats or an accumulator vreg).
3. NOTHING in this file: IR convention (a dest is a def or a store through an address already loaded).

**Tried.**  2, 3: `out/vla30_memcpy_ret.c` (`p = memcpy(&cur, &gsrc, 12)`, loop stores `p[0]`, reads `cur.a`): same. `out/vla30_nested_glh.c`: same. No instruction shape was found that names an address from a dest or a word this scan does not read.

**Open.**  The scan is also the slow path of `licm_addr_taken`; whatever it misses, the cache misses too (they share the test).

## `licm_q_may_clobber_memory`

- hash: abf3dcec06
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when the instruction is a call of anything but a CONST callee, or has any hazard other than reads, flags, call setup, control flow, joins, VLA, volatile and frame writes.

**Needs.**
1. Every call has `IR_HZ_CALL`; argument instructions do not.
2. Every instruction that can change what a callee reads has `CALL`, `MEM_WRITE`, `ASM`, `NONLOCAL`, `CHAIN`, or an lvalue destination.
3. Nothing the mask drops can change memory a callee reads.

**Checked by.**
1. `licm.c:112`; `op_props.h:37-39` (only `FUNCCALLVAL/VOID` carry `IR_HZ_CALL`, `FUNCPARAM*` only `IR_HZ_CALL_PARAM`).
2. `licm.c:125-132` plus `ir_q_instr_hazards` (`DEST_LVAL`, `code.md:660`); `op_props.c:107-119` gives `IR_HZ_MEM_WRITE` to `CALLARG_STACK`, `INIT_CHAIN_SLOT`, `STORE`, `STORE_INDEXED`, `STORE_POSTINC`, `BLOCK_COPY` only.
3. NOTHING, by reading `op_props.h`: `MEM_READ`, `SRC_LVAL`, flags, `CALL_PARAM/SEQ`, `UPDATES_SRC`, `BRANCH`, `RETURN`, `TRAP`, `JOIN`, `HINT` are no writes. `VLA` moves SP and stores nothing; a volatile store keeps `DEST_LVAL`; `DEST_STACKOFF` is a frame write, which `licm_loop_may_clobber` covers for VAR vregs and `licm_slot_addr_escapes` for slots without a vreg.

**Tried.**  3: `out/vla30_memcpy_ret.c`, `out/vla30_nested_glh.c` ran lines 112-132 without a difference; no instruction that writes what a callee reads and carries none of the kept hazards was found in `op_props.c`.

**Open.**  A frame write to a slot without a vreg (dest `STACKOFF`, vreg -1) is not a clobber here; only the direct slot-read path is gated against it.

## `cfg_loop_may_clobber_memory`

- hash: 4e100431ab
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when any instruction of the blocks marked in the loop clobbers memory (`licm_q_may_clobber_memory`).
**Needs.**  none beyond the types, except that the CFG's block ranges cover every instruction of the natural loop and its edges include those of an `asm goto`: NOTHING here (the CFG builder, another file). The dominance-based LICM refused the loop of `out/vla30_ag_glh.c` correctly (`TCC_DISABLE_PASS=licm_global_load` keeps the load in the loop), which is that property holding for that program.

## `glh_is_value_consumer`

- hash: 9d5f469ade
- status: draft
- report: licm-global-load-asm-goto-backedge-outside-range.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  0 for the ops whose `SYMREF` operand names an address (`LOAD_INDEXED`, `LOAD/STORE_POSTINC`, `STORE`, `STORE_INDEXED`, `LEA`, `VLA_ALLOC`, `BLOCK_COPY`), 1 for every other op.
**Needs.**  none beyond the types, except: no other op takes an address in a source `SYMREF` operand with `is_lval` set. Nothing found in the op list; an array that decays (`f(arr)`, `"r"(arr)`) is not lval and is not a candidate. Ran in all `vla30_ag_*` programs (hit through the caller's loop range, not through this table).

## `glh_dest_is_local_slot`

- hash: 700241a015
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when a store's destination is a named local (VAR vreg) or a frame slot, i.e. cannot be a global.

**Needs.**
1. An lval destination carrying a VAR vreg is a store to that variable's own home, never through a pointer it holds.
2. A `STACKOFF` local destination is a frame slot.
3. A symbol destination is never local.

**Checked by.**
1. NOTHING in this file: IR convention (a pointer variable is read by `LOAD` into a temp first, so a store through it has a TEMP destination).
2. `licm.c:204-205`.
3. `licm.c:199-200`.

**Tried.**  1: `out/vla30_ag_glh2.c`, `vla30_ag_cond2.c`, `vla30_nested_glh.c` ran lines 199-206 (returns 1 for `s`, `k`); no program shape was found in which a store through a pointer has a VAR destination.

## `glh_single_def_of`

- hash: 29e92f7a4c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The index of the only instruction that defines a temp vreg, or -1 when there is none or several.

**Needs.**
1. Every write of the temp is an op with a destination whose vreg is the temp and that is not an lvalue.

**Checked by.**  1: `licm.c:215-217` (NOP skipped, `has_dest` required, lval dest and other vregs skipped); that a temp has at most one such write is the front end's SSA form for temps: NOTHING here, and harmless when false (two defs give -1, the caller refuses).

**Tried.**  `out/vla30_ag_glh2.c`, `vla30_ag_cond2.c` ran lines 211-223 (found the `ADD` that forms `tbl + k`). Nothing further: a false -1 only costs the hoist.

## `glh_addr_confined_sym`

- hash: 258613a63e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The one global object a stored-through address can name, when the address is `&X`, or a temp defined once as `ASSIGN`/`ADD`/`SUB` over such an address; else NULL.

**Needs.**
1. `&X + v` / `&X - v` stays inside X.
2. The temp has one definition, of `ASSIGN`, `ADD` or `SUB`, within 4 links.
3. `global_base_share`'s re-based store (neighbour symbol, constant delta) is never taken for the neighbour: some component must be non-immediate.
4. Weak and volatile symbols are refused.
5. The `Sym*` identifies the object (no second symbol for it).

**Checked by.**
1. Language rule: leaving X is undefined (`licm.c:270-274`).
2. `licm.c:254`, `259`, `263`.
3. `licm.c:247-248`, `271-274` (`saw_var`), with the callers passing 1 for `STORE_INDEXED` (`licm.c:331`) and refusing an immediate index outright (`licm.c:329-330`); `global_base_share.c:209-221` emits an immediate index only.
4. `licm.c:250`.
5. NOTHING here.

**Tried.**  `out/vla30_ag_glh2.c`, `vla30_ag_cond2.c`: lines 245-271 ran, the write was confined to `tbl`, the read of `G` hoisted and right in the nested/sequential programs. 5: not tried, it is the open report `licm-global-load-ignores-alias-symbol.md`.

**Open.**  Line 274 follows `s1` for `SUB` as well as `ADD`; a left operand that is not an address makes an integer, and storing through it is not a valid program.

## `glh_note_write`

- hash: 6c05d5badd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records a written symbol once, or sets `unknown` for NULL or when the list is full.
**Needs.**  none beyond the types. Must agree with `glh_writes_sym` (same `Sym*` equality, `unknown` first): `licm.c:288-298` and `372-376` do.

## `glh_writes_sym`

- hash: bf057ce490
- status: draft
- report: licm-global-load-asm-goto-backedge-outside-range.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when writes are unknown or the symbol is among those recorded.
**Needs.**  none beyond the types; the answer is only as complete as the list `glh_collect_global_writes` gives it.
**Tried.**  In `out/vla30_ag_glh.c` it returned 0 for `G` because the collector never showed it the store past `end_idx`; the fault is in the caller's loop range, the hit is the reported bug.

## `glh_operand_is_global_value`

- hash: 6da687d2ab
- status: draft
- report: licm-global-load-asm-goto-backedge-outside-range.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 for an lvalue `SYMREF` operand of a global that is not a struct: a global read as a value, a hoist candidate.
**Needs.**  none beyond the types, except: an lvalue `SYMREF` operand is a value read, and its width and signedness come with the operand. Signedness: open report `licm-global-load-merges-signedness.md`. Volatility is left to the caller (`licm.c:465`, checked there). Ran in all `vla30_ag_*` programs.

## `glh_shift_after`

- hash: bc8527a7ac
- status: draft
- report: licm-global-load-asm-goto-backedge-outside-range.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Moves the indices of every loop after the one just processed, and their body lists, forward by the number of instructions inserted at `pos`.

**Needs.**
1. Header, start, end and preheader of each later loop are shifted when at or past `pos`.
2. Body indices are shifted once, also when two loops share list cells.
3. Earlier loops, left stale, are not used again.
4. Switch tables past `pos` are not shifted, so the caller must refuse such functions.
5. Jump targets are moved by `tcc_ir_insert_instruction_before`.

**Checked by.**
1. `licm.c:392-397`.
2. `loop_detect.c:302-329` (`done` array over shared ramp cells).
3. `licm.c:2449-2451` (loops re-detected when the pass hoisted anything); `licm.c:1156-1158` (the post-rotation run frees them right after).
4. `licm.c` entry scan: `SWITCH_TABLE`/`IJUMP` anywhere outside the range sets `bad`.
5. NOTHING here (another file).

**Tried.**  `out/vla30_nested_glh.c` (inner loop reading `B` inside an outer reading `A`, then a third loop after both): 9 of 9 lines ran, three hoists, result right. 5: the back edge and the `asm goto` label of `out/vla30_ag_glh.c` both land on the header after the inserted load.

## `licm_vset_key`

- hash: beddd41eef
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  `type * stride + position` for an ordinary vreg inside the set, else -1.
**Needs.**  none beyond the types: a -1 sends the caller to the slow way (`licm.c:736`, `licm.c:2742`).

## `licm_quad_operands`

- hash: 58dc0eddd0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Collects dest, src1, src2 and MLA's accumulator of a quad; returns how many.
**Needs.**  The pool order is dest, src1, src2, fourth word. `code.md:1601` (`tcc_ir_op_get_accum` reads `operand_base + 3`); `SELECT` has src2 (`codegen.c:7261` reads dest, src1, src2, cond); the other `IROP_A_SLOT3` ops (`op_props.c:30-116`) hold an accumulator, an immediate scale or a condition there. Bounds are guarded (`licm.c:662`, `667`, `671`).

## `licm_max_vreg_pos`

- hash: 1dc5ccc354
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  An upper bound on every vreg position: the largest of the three allocation counters.
**Needs.**  none beyond the types: too small a bound only sends vregs to the slow way (`licm.c:736`, `licm.c:2742`), too large only wastes memory.

## `licm_quad_mentions_vr`

- hash: aa393f4277
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when any operand word of the quad carries vreg `vr`.
**Needs.**  Every mention of a vreg is in dest/src1/src2/accumulator words: the same layout fact as `licm_quad_operands`. The comparison ignores the tag, so an immediate or symbol that looks like `vr` can only answer 1, which is the safe way for its one caller (`licm.c:938-939`).

## `licm_addr_taken_set_build`

- hash: c4d5d2dc63
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For every vreg with a key in the set: 1 if some instruction has a source operand `&x` naming it.

**Needs.**
1. Same test as `vreg_addr_taken_anywhere` for each vreg it stores; vregs without a key are answered by that function.

**Checked by.**  1: tag/lval test `licm.c:721` against `licm.c:95`; sources only `licm.c:718` against `87-92`; MLA accumulator `licm.c:673` against `92`; NOP skipped `714` against `83`; fallback `licm.c:735-736`. Built once per pass (`licm.c:732-733`): hoisting adds no `&x`, so the cache cannot go stale in a way that matters.

**Tried.**  `out/vla30_memcpy_ret.c`, `out/vla30_nested_glh.c`, `out/vla30_ag_*`: lines 709-725 ran, no difference between cache and slow path observed.

## `licm_addr_taken`

- hash: 89ddf6161f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Address-taken flag, else the cached scan, else the slow scan for a vreg the cache does not hold.
**Needs.**  none beyond the types: `licm.c:730` (flag), `736` (slow way for key -1), `737` (cache). The flag is tested first, so the cache is asked only for vregs the front end did not flag.

## `licm_loop_may_clobber`

- hash: 6a5ab20899
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when a block of the loop clobbers memory, or defines an address-taken named local.

**Needs.**
1. Every memory write is either seen by `cfg_loop_may_clobber_memory` or is the definition of a VAR vreg.
2. A definition of a VAR whose address is taken writes memory other pointers may read.
3. A frame write to a slot without a vreg, whose address escaped, is covered somewhere else.

**Checked by.**
1. `licm.c:746`, `755-761` with the hazard table (`op_props.c:107-119`: frame writes are `STACKOFF` destinations, `DEST_STACKOFF`).
2. `licm.c:761` with `licm_addr_taken`.
3. NOTHING here; the direct slot-read path asks `licm_slot_addr_escapes` (`licm.c:2783-2784`).

**Tried.**  3: `out/vla30_memcpy_ret.c` (`p = memcpy(&cur, &gsrc, 12)` outside the loop, loop writes `p[0]` and reads `cur.a`): same, the read was not hoisted wrongly.

## `licm_is_direct_var_read`

- hash: 2db2be05c8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 for a non-volatile read of a named local (VAR vreg, not a pointer slot) whose address is never taken.
**Needs.**  All four on lines: local and not llocal `licm.c:771`, VAR type `773`, not volatile `775`, address not taken `777` (through `licm_addr_taken`). Ran in every program of this group without a difference.

## `licm_x86_var_read`

- hash: f58099492e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  On ARM (this target) always 0 (`licm.c:797-798`); under `TCC_TARGET_X86_64`, 1 for a `LOAD` of a direct var read of int width.
**Needs.**  none beyond the types on this target; the x86_64 body (`licm.c:786-795`) was not exercised.

## `licm_def_totals_build`

- hash: 90dfab725d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For every vreg with a key: how many instructions of the CFG blocks define it.
**Needs.**  none beyond the types: a vreg without a key is not counted and the caller then walks the blocks itself (`licm.c:2742`); instructions outside every block cannot run.

## `licm_vt_home`

- hash: 5919957fc4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The hash slot of a vreg in the table.
**Needs.**  none beyond the types (multiply-shift hash, masked to the table size).

## `licm_vt_reset`

- hash: 58fecc902c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Clears the table to a power-of-two size of at least 16 and twice the entry count, growing the array when needed.
**Needs.**  none beyond the types: `licm.c:851-853` keeps the load factor at most one half, so `licm_vt_find` always meets an empty slot; `licm.c:861` zeroes `size` entries. The caller passes the count of dest-defining instructions of the loop (`licm.c:2571-2574`), an upper bound on the entries.

## `licm_vt_find`

- hash: f67fa25608
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The entry of a vreg, or NULL.
**Needs.**  none beyond the types: linear probing stops at an empty slot (`licm.c:872-873`), which exists at load factor one half; `vr <= 0` is NULL (`866-867`).

## `licm_vt_add`

- hash: eefc2714ad
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  The entry of a vreg, created with `def_at = -1` when new.
**Needs.**  none beyond the types: the loop at `licm.c:880-881` ends for the same reason as `licm_vt_find`; the caller adds only `vr >= 0` (`licm.c:2582-2583`), and a `vr == 0` entry is a harmless key that `licm_vt_find` never returns.

## `licm_is_direct_slot_read`

- hash: 0be3113d99
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 for an lvalue `STACKOFF` operand of a frame slot that is not a pointer slot and carries no vreg.
**Needs.**  none beyond the types: `licm.c:895-896`. It only selects; whether such a read is invariant is decided by `licm_slot_read_is_invariant` (`licm.c:1113-1135`).

## `licm_name_is_noncapturing_mem`

- hash: 8a34cdec5e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 for `memcpy`, `memmove`, `memset` and the `__aeabi_mem{cpy,move,set,clr}[48]` helpers: callees that touch only the bytes their pointer arguments name and keep no pointer.

**Needs.**
1. The name is the library function's, not a function of the program that happens to be called the same.
2. `ir_opt_helper_table_name` gives the library name for a callee the front end rewrote to a helper.
3. Each callee stores or publishes no pointer argument.

**Checked by.**
1. NOTHING: by the reserved names of the ABI (a program that defines `memset` is not a valid program).
2. NOTHING here (another file); `licm.c:1013`.
3. NOTHING: the library's contract (`licm.c:908-917` only match names).

**Tried.**  `out/vla30_memcpy_ret.c`: `memcpy` was inlined, lines 907-918 did not run.

**Open.**  Not exercised: no program reached the matching lines.

## `licm_instr_in_loop`

- hash: 8acea9f839
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when an instruction index lies in a block marked in the loop.
**Needs.**  none beyond the types.

## `licm_vreg_touched_elsewhere`

- hash: 9415152464
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when any instruction other than `def_idx` mentions a vreg; 0 for a vreg below 0.

**Needs.**
1. Every mention of the vreg is in a word `licm_quad_mentions_vr` reads (dest, src1, src2, accumulator of a non-NOP op; call arguments are their own `FUNCPARAM` ops).
2. "Untouched" for `vr < 0` must mean nobody keeps the value: the caller uses it on the destination of a value-returning call and, on 0, takes that call's pointer arguments as non-escaping.

**Checked by.**
1. `licm.c:938` with the layout fact of `licm_quad_operands`.
2. `licm.c:933-934` returns 0 for `vr < 0`; whether a `FUNCCALLVAL` can have a destination that is not a vreg and still keeps the returned pointer (an lvalue destination, a slot without vreg): NOTHING.

**Tried.**  2: `out/vla30_memcpy_ret.c` (`p = memcpy(&cur, &gsrc, 12)`): same; the IR dump was not read far enough to say which destination shape the call had.

**Open.**  The shape of 2: a `mem*` call whose returned `dst` is stored by an lvalue destination without a vreg would let the slot's address escape while its arguments count as safe.

## `glh_collect_global_writes`

- hash: 8784a61b89
- status: draft
- report: licm-global-load-ignores-alias-symbol.md, licm-global-load-asm-goto-backedge-outside-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Collects the set of named globals the loop body may write (`w->syms`), or sets `unknown` when any write cannot be placed.

**Needs.**
1. Every memory write in the loop is either a local slot, placed in one named global, or sets `unknown`.
2. A write placed in symbol X really cannot reach another object (no alias symbol, no weak/interposed symbol, no global_base_share re-basing).
3. An address chain `Sym +/- v` stays inside Sym: the displacement is an offset, not a difference of two addresses (a difference added to another pointer escapes).
4. The loop body list covers every instruction in the loop (blocks past end_idx, asm goto back edges).
5. Calls, asm, block copy, postinc stores, setjmp-like ops are unknown unless the callee is const-pure.
6. The single-def of a TEMP used in the chain is the only def (glh_single_def_of scans the whole function).
7. Volatile / alias targets are not mistaken for distinct objects.

**Checked by.**
1. 321-326, 363-366 (default: any lval dest not a local slot is unknown); 337-348 STORE.
2. 344 and 253 refuse weak symbols; global_base_share via saw_var (332-334, 250). Alias symbols: NOTHING (known report licm-global-load-ignores-alias-symbol.md).
3. NOTHING: lines 266-277 follow s1 of a SUB or ADD through a non-symref s1 and treat the other operand as a displacement; `dst + (&a[i]-base)` is then confined to a.
4. NOTHING here (loop->body_instrs and start/end_idx range, line 315 skips outside; known reports licm-global-load-asm-goto-backedge-outside-range.md).
5. 350-355, 321-325, 359.
6. 213-227 (whole function scan, 220 skips lval-dest writes).
7. 253 volatile symbol refused for addr chains; direct store at 344 does not check volatility (irrelevant to which sym is written).

**Tried.**
- 3: out/c1.c, b1.c, b2.c (`dst + (&a[i]-base)` and `(uintptr_t)&a[i] + d` into a struct global, load of that global in the loop): judge "unclean", gcc -O2 itself hoists the load (treats it as confined to a), so no verdict; tcc's result not judged.
- 3: out/b3.c (`a + d + 4*i`): same.
- 3 with an asm barrier on the pointer (c2.c, c3.c): same, an asm in the loop makes everything unknown, so the path is not reached.
- a1.c, a2.c: unclean (my programs overflowed the target under ASan); a3.c missed.
- 1, 5, 6, 7 not attacked.

**Open.**  Condition 3 is the likely hole (same family as load-cse-confines-address-difference-to-symbol.md), but I could not get a program that gcc -O2 does not itself miscompile, so no verdict. Alias symbols, asm goto and volatile not attacked beyond the open reports. Lines 357-368 default path only read.

## `fph_note_write`

- hash: 7d1731983f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Kills any candidate hoisted load in `locs[0..nlocs-1]` that instruction `qidx` in `loop` may write, dispatching calls, `STORE`/`STORE_INDEXED`, and hazard-marked writes to `fph_kill_all` or `fph_note_write_placed` while preserving `YfAlias`-exclusive candidates when provably unaliased.

**Needs.**
1. Any non-`CONST` call kills all candidates unless `ya` proves every writable pointer argument cannot alias an exclusive candidate's root.
2. Any write op (`STORE`, `STORE_INDEXED`, or any instruction with `IR_HZ_MEM_WRITE | IR_HZ_ASM | IR_HZ_CHAIN | IR_HZ_NONLOCAL`) either passes a valid placed base operand `w` to `fph_note_write_placed` or calls `fph_kill_all`.
3. Every `YfAlias`-exclusive candidate saved across `fph_note_write_placed` cannot alias `w`'s base `wbase` (`wbase >= 0` and `!tcc_ir_yf_alias_may(ya, ex, wbase)`), and `fph_yf_call_args` collects all writable pointer args up to the matching call's start.
4. `STORE_INDEXED` passes `variable_off = 1` so `fph_note_write_placed` kills all offsets of matching root.

**Checked by.**
1. Lines 1450-1472 (`tcc_ir_get_func_purity(ir, callee) >= TCC_FUNC_PURITY_CONST`, `ya` loop, else `kill_all`).
2. Lines 1473-1494 (`STORE`/`STORE_INDEXED` -> `have_w = 1`; `IR_HZ_MEM_WRITE` with `has_dest && dest_is_lval` -> `have_w = 1`; `STORE_POSTINC` has `dest.is_lval == 0` so falls into `kill_all`; `BLOCK_COPY` has `STACKOFF` dest so `fph_note_write_placed:1551` calls `fph_kill_all`).
3. Lines 1454-1467, 1502-1522 (`wbase >= 0 && !tcc_ir_yf_alias_may(ya, ex, wbase)`).
4. Line 1477 (`variable_off = (q->op == TCCIR_OP_STORE_INDEXED)`).

**Tried.**  `out/p11_fph_restrict_and_writes.c` (`same` on QEMU/hosts; `irexec` flagged `test_fph_disjoint` because `irexec` ignores C11 6.5p7/`restrict` aliasing when synthesising random buffers), `out/p12_fph_coverage_and_bugs.c` (`same`, 35/48 lines covering calls, `STORE`, `STORE_INDEXED`, `BLOCK_COPY`, `INLINE_ASM`, `STORE_POSTINC`).

**Open.**  The `ya != NULL` (`-fyasc-facts`) paths (lines 1455-1468, 1506, 1517, 1522) were not exercised by plain C tests.

## `fph_note_write_placed`

- hash: 2c4428f278
- status: draft
- report: struct-copy-int-chunks-marked-nonpointer-writes.md, anon-union-designator-store-not-marked-union.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Updates `locs[0..nlocs-1]` for a placed write `w` at `qidx`: kills unmarked candidates, skips non-pointer scalar writes under C11 6.5p7, resolves `w` via `fph_strip_ex`, and kills candidates with a different root, `variable_off`, or overlapping `[off, off + width)`.

**Needs.**
1. Any candidate without `IROP_AUX_ALIAS_PTR` (`!locs[c].marked`) is killed before type-based disambiguation (`irop_access_alias_ptr(w)`).
2. `irop_access_alias_ptr(w)` is set ONLY when `w` stores a non-pointer, non-char, non-union-member, non-bitfield scalar object (so it cannot alias a pointer-typed `locs[c]`).
3. Base resolution (`fph_strip_ex`) succeeds only when `w` is an lval `VREG` (or non-lval `VREG` for `STORE_INDEXED`) whose root is fixed for the loop (`PARAM`, non-addrtaken `VAR`, or loop-invariant vreg), otherwise `fph_kill_all`.
4. Different-root candidates (`locs[c].root != wr`) are killed; same-root candidates are killed if `variable_off` or if `[locs[c].off, locs[c].off + locs[c].width)` overlaps `[woff, woff + wwidth)` with positive widths.

**Checked by.**
1. Lines 1531-1536.
2. Line 1541 checks `irop_access_alias_ptr(w)`, trusting `source/ir/gen/put.c: ir_put_lvalue_writes_nonpointer` (which has open reports `struct-copy-int-chunks-marked-nonpointer-writes.md` and `anon-union-designator-store-not-marked-union.md` where `IROP_AUX_ALIAS_PTR` is set on struct-chunk or anon-union stores).
3. Lines 1546-1568 (`fph_strip_ex` called with `depth=4`); `licm-field-ptr-hoists-over-pointer-change.md` documents a separate bug in `fph_strip_ex` (`n == 1` conditional def).
4. Lines 1569-1595; NOTHING guards `wwidth == 0` if `ir_opt_store_btype_size_bytes(irop_get_btype(w))` returns 0 (`IROP_BTYPE_STRUCT`/`NONE`), though `STORE` of scalar `btype` has width 1/2/4/8 and `BLOCK_COPY` is killed at line 1551.

**Tried.**  `out/p11_fph_restrict_and_writes.c` (`same` on QEMU/hosts), `out/p12_fph_coverage_and_bugs.c` (`same`, 18/35 lines; `STORE_INDEXED` and same-root kills exercised).

**Open.**  Lines 1548-1553 (`STORE_INDEXED` through `fph_note_write_placed`) were not reached after an earlier `licm_field_ptr` decline or un-marked kill (`1532` killed unmarked `it->p` or `it->p` was `marked` and `arr[i]` hit `STORE_INDEXED`).
