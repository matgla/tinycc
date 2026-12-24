# source/opt/ra/branch_thread.c

## `bt_run`

- hash: 311fa9cefd
- status: draft
- report: setif-window-fuse-join-nop-target.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  One round of jump threading on the de-SSA'd IR: for every join J (copies, then TEST_ZERO/CMP, then JUMPIF or SELECT) it redirects each edge into J whose tested value is known (constant, branch fact, SETIF, twin compare) straight to the successor J would pick, with J's still-needed copies as a pad, deletes J when all edges thread, and NOPs constant moves nothing reads any more. Returns the number of threaded edges.

**Needs.**
1. Every branch into J (JUMP/JUMPIF/switch table/fall-through) is counted, so "single entry" claims in the walks are true (no IJUMP, label addresses, asm goto, setjmp).
2. The value tested at J is what the edge fact says: J's copies are followed back correctly, and widths/extension on the way (narrow, mixed signedness) do not change what an equality or ordering decides.
3. Nothing between the fact (constant move, branch, SETIF) and the end of the edge redefines or aliases the vreg (partial writes, writes through operands, switch loads, setjmp).
4. The successor does not read the flags J's test would have set, and J's own range is not the successor.
5. J's copies that the successor still reads are executed on the threaded path, in order, exactly once; a pad needs every other path into the successor to be a jump (or J's fall-through with idempotent copies).
6. Two joins that put inserts or pads in front of the same successor (or a SELECT block and a pad) do not run each other's copies.
7. A SETIF removed on an edge is dead past the edge on both successors and in the pad copies; a constant move NOPed afterwards is read nowhere.
8. A fall-through edge is threaded only when J goes (all edges decided, no switch-table edge).
9. SELECT join: every edge decided; side blocks hold J's copies, the move of the chosen value and a jump past J, fall-through edge's side first.
10. The renumbering in bt_apply_inserts (branch targets, switch tables, pads, defs) is consistent for several inserts before one index.

**Checked by.**
1. branch_thread.c 1297-1326 (JUMP, JUMPIF, SWITCH_TABLE incl. default); caller (line 1590-1600): indirect jumps, label address, asm goto, returns-twice.
2. bt_parse_join 359-371 (width of J's copies), bt_decide 753-800 (decides only what a narrow or mixed width allows).
3. bt_edge_fact 665-746 (stops at defs, bt_writes_operands/bt_names, switch loads, setjmp), bt_twin_fact 585-660.
4. bt_flags_safe 891-905, line 1440 (s inside J).
5. bt_needed_copies 1090-1120; lines 1446-1450 (idempotent or preceded by an unconditional); bt_apply_inserts 973-975.
6. SELECT claim only: lines 1442, 1490. EDGE-versus-EDGE claims on the same successor: NOTHING (claim[] is set at 1544 but read only for SELECT).
7. bt_live_at 837-888 for the SETIF live test (1460-1471) and the final dead-def pass 1555-1563.
8. lines 1479, 1507 (`all`, `blocking`).
9. bt_thread_select 1215-1251, line 1490.
10. bt_apply_inserts 938-1032 (sorted by before/seq, at[]/shift[]).

**Tried.**
- 6. Two joins whose pads land in front of the same successor, each needing its own copies: q1.c (shared error sink, chained error variables, loop variant) and p1.c. The copies were coalesced or went through phi copies in the predecessors, so no J copy was read at a shared successor: same. Attacked, not guarded.
- 2. Narrow widths: m1-m4 (random always_inline chains over uint8/int8/uint16/int16/int/unsigned, 12 constants x 12 immediates x 6 tests; threading ran): same. n1-n4 (direct narrow stores): the front end folded them, threading did not run.
- 7. SETIF edges with the value live or dead past the edge (e1.c, with ra:setif_fuse on and off): same; SETIF removal ran (1460-1468).
- SELECT join threading with copies and shared reads (f1.c): same; select threading ran (1492-1495).
- Switch-table edges into J, shared case labels (k1.c): same; the blocking path ran.
- Twin compare (l1.c, l2.c, l3.c with __atomic_compare_exchange_n, operands rewritten between): same; the twin walk ran but few edges thread.
- Loops with J inside, back edges (a3.c, c3.c, d2.c): same.
- Side find: b1.c (a bool joined from two compares, then tested) is a "hit" whose fault is in ra:setif_fuse (setif_window_fuse), not bt_run (wrong with ra:branch_thread off, right with ra:setif_fuse off). Reported as setif-window-fuse-join-nop-target.md.

**Open.**
- Helpers not read (not in code.md): bt_copy, bt_scalar_temp, bt_movable, bt_value_bits, bt_copied_before, bt_setif_twin_fact, bt_twin_branch, bt_succs, bt_q_pad_ins, bt_q_select_move, bt_sweep_unreachable. Condition 3 is only as strong as bt_writes_operands/bt_names.
- Condition 6 has no guard; I could not build a program that forms it.
- Lines never run: 1428-1430, 1443, 1449-1450, 1469 (twin on a SELECT join, SELECT-claimed successor, non-idempotent fall copies, copy read of the SETIF vreg).
- Weak: threading with pads (1523) ran only in l3.c; J with copies that survive coalescing is hard to produce from C.

## `bt_apply_inserts`

- hash: 1d7c918016
- status: draft
- report: ra-branch-thread-stale-frame-scope-end.md
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: rewrites

**Says.**  Inserts the queued moves and branches into the instruction array and renumbers branch targets, switch tables and `defs[]`.

**Needs.**
1. Every `before` is in [0, n], and `seq` is a permutation of 0..nins-1.
2. Every JUMP/JUMPIF and switch table target is renumbered, and lands after what was put in front of it.
3. A pad jump lands on the first inserted instruction of its pad, or on its side block.
4. A branch to a NOP in front of an insertion point does not run into instructions meant for other edges.
5. Entries the IR branches do not show (`&&label`, asm goto, setjmp) do not exist.
6. Every other stored instruction index (frame object scope start and end, label positions) is renumbered.
7. An inserted move reads the operands of an instruction that still has them (not NOPed since it was queued).
8. Operands survive pool reallocation, and copied operands carry no side-table annotation.
9. The new array is large enough, and the new instructions have valid operand bases and orig_index.
10. Targets of inserted and retargeted branches get `is_jump_target`.

**Checked by.**
1. `branch_thread.c: bt_run, bt_thread_select, bt_q_insert`
2. 956-964, 977-985
3. 966-975
4. NOTHING for pad copies. For SELECT blocks, `bt_run`'s `claim[]` and `next_real` in `bt_thread_select`.
5. `branch_thread.c: ra_thread_known_branches`
6. NOTHING for frame scopes (report). Labels are used by asm goto, excluded by `ra_thread_known_branches`.
7. NOTHING
8. 1004-1008 read both values before adding; `bt_copy` and `bt_select_threadable` reject annotations.
9. 988-991, 1000, 1018
10. `branch_thread.c: bt_sweep_unreachable` (runs when `threaded`)

**Tried.**
- 4: c6 (loop-carried copies; ran the pad-jump and inserted-move lines) was "same". Whether it had a jump to a NOP before a successor was not checked. c1, s5, s6 were "same" but queued no copies, so they do not test this.
- 6: s3 and s4 are hits (report). s1 and s2 were "same".
- 7: s8, c4 (inline atomics) and c6 ran the inserted-move lines and were "same". None is known to have NOPed a `copy_from`.

**Open.**
- 4: jumps to NOPs exist in this IR. Whether `bt_run` can leave one in front of a successor with pad copies is not settled.
- 7: whether a SETIF chain NOPed by a later join can be an earlier join's `copy_from`. No run reached it knowingly.
- The effect of a stale scope start, and of stale scopes on the loop test in `frame.c`, was not attacked.
- Line 991 (array growth) never ran in any judged program. c2, c3, c5 and s7 never reached the function.

## `bt_sweep_unreachable`

- hash: 4e4dde5dbf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Turns every instruction not reachable from index 0 into a NOP (in place, no index moves), sets is_jump_target on the targets of the remaining JUMP/JUMPIF, and returns the count removed.

**Needs.**
1. Every IR edge is followed: JUMP/JUMPIF target, every switch table entry and default, fall-through.
2. No entry exists without an IR edge (computed goto, asm goto label, setjmp or non-local goto re-entry).
3. An op is treated as not falling through only if it really never reaches i + 1 (RETURNVALUE/RETURNVOID included).
4. No op outside the listed ones branches.
5. The worklist cannot overflow and ignores out-of-range targets (n = epilogue).
6. NOPing leaves no consumer of outside data (switch table of a removed dispatch) acting on removed code.
7. Every remaining branch target, switch targets included, carries is_jump_target afterwards.
8. Instruction indices held elsewhere stay valid.

**Checked by.**
1. branch_thread.c:1043-1063.
2. branch_thread.c:1595-1603 (caller ra_thread_known_branches); func_has_asm_goto is set at ir/gen/asm.c:58, func_has_label_addr at frontend/gen/expr/primary.c:1979.
3. branch_thread.c:102-119, 1062; ir/codegen.c:6738-6790 (a return emits its own jump to the epilogue, so removing the JUMP after it is safe).
4. branch_thread.c:1049-1063; agrees with the control ops named in ir/cfg.c:75-130 (INLINE_ASM edges are asm goto only, see 2).
5. util/block_scan.c:281 (bounds and dedup); branch_thread.c:1039-1040.
6. ir/codegen.c:1869 skips a table with table_code_addr <= 0 (zeroed at frontend/gen/stmt/switch.c:157). Other table walkers seen (codegen.c:1825, regalloc_entry.c:976) only mark targets.
7. JUMP/JUMPIF: branch_thread.c:1074-1083. Switch targets: not set here; relies on the flag set earlier travelling with the instruction (branch_thread.c: bt_apply_inserts copies old[i] and remaps the tables to it).
8. branch_thread.c:1070 (op changed only). Inserted indices before the sweep are the open report ra-branch-thread-stale-frame-scope-end.md.

**Tried.** No condition is NOTHING. Judged: switch table after a threaded test and switches inside loops (a.c), goto loops and a Duff-style switch (b.c), VLA loop and exit paths (d.c), setjmp plus dense switches (e.c): all same. c3.c (computed goto, asm goto): missed, 0 lines ran, as the gate intends.

**Open.** Non-local goto from a nested function was not run (the judge's clang rejects nested functions); the gate on NL_SETJMP was only read. e.c ran all lines, but whether its setjmp function itself reached the sweep was not checked (the gate should stop it). Not checked that every table walker was inspected for 6.

## `bt_is_uncond`

- hash: a81204234c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops after which control never falls through.

**Needs.**
1. every non-fall-through op is listed
2. unlisted ops really fall through (so 0 is safe for the scans)

**Checked by.**
1. lines 106-114 list JUMP, IJUMP, SWITCH_TABLE, RETURN*, TRAP, LONGJMP, NL_LONGJMP, BUILTIN_RETURN; I found no other terminator in the op list (noreturn calls fall through in the IR)
2. n/a for a predicate that only gives up a scan later

**Tried.**  Op list of tccir.h compared with the case list; p1-p3 ran it.

**Open.**  A fall-through-missing 'no' means bt_value_bits/bt_copied_before keep walking past it only if the op is absent; none found.

## `bt_reads_flags`

- hash: fcc8abf555
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops that consume condition flags.

**Needs.**
1. every flag reader is listed (JUMPIF, SETIF, SELECT, and the carry readers)

**Checked by.**
1. line 123 lists JUMPIF/SETIF/SELECT only; ADC_USE and SUBC_USE (op_props.c: IR_HZ_FLAGS_READ) are not listed

**Tried.**  No program: the carry readers consume flags of an ADC_GEN/SUBC_GEN, which bt_flags_safe scans past without finding J's compare as the producer; no way found to put one first in a successor.

**Open.**  Whether a successor can start with ADC_USE reading carry that J's skipped CMP would have set: not constructed.

## `bt_sets_flags`

- hash: ca7415bdee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops that overwrite the flags (CMP, TEST_ZERO, FCMP, calls).

**Needs.**
1. listing fewer ops than really clobber flags is only conservative for bt_flags_safe (the scan continues to look for a reader)

**Checked by.**
1. line 128-129; ADC_GEN/SUBC_GEN and others are missing but that only makes bt_flags_safe stricter

**Tried.**  p2.c ran it.

**Open.**  nothing

## `bt_has_slot3`

- hash: 00b39d8eaa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops with a fourth operand at pool[operand_base+3].

**Needs.**
1. MAC ops, LOAD_INDEXED, STORE_INDEXED, SELECT are all the ops with a 4th operand
2. an op with the slot really has it in the pool

**Checked by.**
1. line 134; config.c comments name MLA/UMAAL (tcc_ir_op_is_mac), SELECT cond; UMULL/SMULL have a 64-bit pair dest, not a 4th operand
2. pool layout by construction in the IR gens

**Tried.**  p2.c (SELECT/ cond paths) same.

**Open.**  Layout of LOAD_INDEXED/STORE_INDEXED slot 3 taken from the header comments, not re-read.

## `bt_slot`

- hash: 9ab28c526c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the operand in slot s (0 dest, 1 src1, 2 src2, 3 extra) or IROP_NONE.

**Needs.**
1. slots 0-2 follow irop_config has_* flags
2. slot 3 index is inside the pool (operand_base+3 < count)

**Checked by.**
1. lines 139-144 via tcc_ir_op_get_* (which also check the pool bound)
2. NOTHING: line 146 reads iroperand_pool[q->operand_base + 3] unchecked, unlike the get_* helpers

**Tried.**  p2.c reached lines 141-145 (SELECT); no program tried an out-of-pool read: the IR gens always push 4 operands for these ops.

**Open.**  Whether any pass can create a slot-3 op with fewer than 4 pool entries.

## `bt_annotated`

- hash: 8dd5f3a7be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if a side table (barrel shift, shift64 dead half, zero half64, bfi params) annotates q.

**Needs.**
1. every side annotation that changes an op's meaning is checked

**Checked by.**
1. line 152-153 four accessors; each checks orig_index bounds (tccir_operand.c:1299-1350)

**Tried.**  p1-p3 ran it.

**Open.**  Other side tables of IRState not enumerated.

## `bt_scalar_temp`

- hash: 6f9a28a9de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a plain register TEMP operand of int8/16/32 type.

**Needs.**
1. vreg valid, tag VREG, not lval/llocal/local
2. vreg type TEMP
3. btype is 8/16/32-bit integer (not float, not 64)

**Checked by.**
1. line 160
2. line 161
3. lines 163-164

**Tried.**  p1 (narrow chars/shorts), p2, p3.

**Open.**  Signedness of the operand is not looked at; callers use bt_bits only.

## `bt_bits`

- hash: 83b39a326d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bit width 8, 16, or 32 of an operand's btype; anything else reads as 32.

**Needs.**
1. operand is a scalar of at most 32 bits (64-bit and float would be reported as 32)

**Checked by.**
1. callers: bt_parse_join:324 after bt_scalar_temp(x); bt_width_add callers after bt_copy/bt_scalar_temp checks; bt_copied_before:444 adds dest of an ASSIGN not checked by bt_scalar_temp (dest may be wider)

**Tried.**  p1 f2/f3/h2-h4 mix widths through ASSIGN chains; no difference.

**Open.**  bt_copied_before dest of a copy of width 64: a vreg-to-vreg ASSIGN with src 32-bit and dest 64-bit would be counted as 32 bits; not constructed.

## `bt_width_add`

- hash: 873069f783
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds one operand's width into a BTWidth (uniform flag, narrowest width).

**Needs.**
1. bt_bits is right for o
2. all operands on the value's way are added

**Checked by.**
1. see bt_bits
2. bt_parse_join:365-366 (dest and src1 of each defining copy); bt_decide's walker adds dest and src1 (src1 not added for constants); bt_copied_before:444 adds only dest, src1 width is not added

**Tried.**  p1-p3 widen/narrow chains (c8 -> int, short -> unsigned short) agreed.

**Open.**  bt_copied_before adds only the dest width, not the source's: a narrower source is not recorded.

## `bt_imm`

- hash: f537ec88f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads a plain IMM32 operand as a sign-extended 32-bit value.

**Needs.**
1. operand is an immediate with no symbol and no lval
2. value fits 32 bits

**Checked by.**
1. line 192
2. IMM32 tag by construction; truncation at line 194

**Tried.**  p2.c with 0x80000000/0xfffffff0 constants.

**Open.**  Unsigned constants compared at 8/16 bits not distinguished from signed; caller masks.

## `bt_copy`

- hash: 9e04633885
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recognizes an ASSIGN between two scalar TEMPs or TEMP <- constant, returning d, s or k.

**Needs.**
1. op is ASSIGN and not annotated
2. dest is scalar TEMP
3. src is a movable constant or a scalar TEMP (not lval)

**Checked by.**
1. line 201
2. line 204
3. lines 207, 212 (bt_scalar_temp excludes lval)

**Tried.**  p1-p3.

**Open.**  nothing

## `bt_names`

- hash: 5b70a4c84c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if any operand slot of q names vreg vr.

**Needs.**
1. all four slots visited and bt_slot right
2. unnamed ops give vr never equals (IROP_NONE vreg -1 vs vr>=0)

**Checked by.**
1. line 222-223
2. vr is TEMP>=0 at all callers

**Tried.**  No program reached it (needs LOAD_POSTINC/ASM in the straight run). out/p5.c (verification, 2026-12-09: a UMULL `(unsigned long long)x * y` in the straight run before the join test) ran all 5 lines, same; out/p4.c (asm/UMULL variants) did not reach it.

**Open.**  nothing

## `bt_defines`

- hash: db49dfce6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if q writes vr as plain (non-lval) destination.

**Needs.**
1. op has a dest
2. dest not an lval store
3. vreg equals vr

**Checked by.**
1. line 231
2. line 233
3. line 233

**Tried.**  p1-p3.

**Open.**  Ops that write a second register (UMULL pair, POSTINC base) are handled by bt_writes_operands, not here.

## `bt_movable`

- hash: 164732d7c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if o is a plain constant or a register vreg of 8/16/32 bits (equal to bt if bt>=0).

**Needs.**
1. constant has no symbol and not lval
2. vreg >=0, not lval/llocal/local
3. width integer and equal to bt

**Checked by.**
1. line 254
2. line 256
3. line 257

**Tried.**  p2 g5 (SELECT) ran all lines.

**Open.**  nothing

## `bt_select_threadable`

- hash: 7b21652044
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a SELECT can be replaced by a move of its src1 or src2: plain non-lval 32/16/8-bit vreg dest, both sources constants or same-width register vregs.

**Needs.**  1. no barrel/shift64/zero-half/bfi annotation on q
2. dest is a plain vreg, not an lval
3. src1 and src2 are each a plain IMM32 or a non-local non-lval INT8/16/32 vreg
4. both sources have the dest's btype

**Checked by.**  1: line 263 (bt_annotated). 2: lines 263, 266. 3: bt_movable via lines 268-269. 4: bt_movable(.., btype(d)) on lines 268-269 (immediates are exempt from the btype check, which is fine for a move).

**Tried.**  p2.c and p6.c (select joins, ternaries); lines 264 and 267 never ran, but the rejecting paths are safe (answer 0).

**Open.**  The condition code (slot 3) is not looked at here; bt_parse_join reads it. A SELECT that reads flags a successor depends on is left to bt_flags_safe.

## `bt_writes_operands`

- hash: 82d0254306
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the ops that change a vreg other than their plain destination, or name operands the pass cannot model.

**Needs.**  1. the list holds every op that writes a vreg through a non-dest slot
2. an op wrongly missing makes the callers' scans walk through a hidden write

**Checked by.**  1: NOTHING proves the list complete; it was compared with the op list in tccir.h by hand. UMULL, ASM_*, POSTINC are there. SMULL and UMAAL are absent, but their result is one 64-bit pair vreg, and every caller only asks about scalar (<=32-bit) TEMPs. 2: callers bt_value_bits, bt_copied_before, bt_setif_twin_fact.

**Tried.**  p3.c, p4.c, p5.c, p8.c reached all 3 lines; no program where a missed op shadowed a TEMP, since I found none that can.

**Open.**  Whether the backend ever splits a 64-bit pair into two scalar TEMP operands before this pass (then SMULL/UMAAL would be missing). Not looked at.

## `bt_value_bits`

- hash: 14e00a4af3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns how many low bits the TEMP vr holds at `at` when the nearest earlier def in the same straight run is an AND with a non-negative immediate; 32 otherwise.

**Needs.**  1. `at` is not a jump target (else other paths reach it)
2. the walk stops at any branch, jump or label before the def (a bound that is wrong on another path)
3. the def is an AND writing vr whole, not annotated, with immediate src2 >= 0
4. no operand-writing op names vr in between
5. mask width is counted from the unsigned value of the 32-bit immediate

**Checked by.**  1: line 389. 2: lines 397, 412 (a label breaks it after a non-def, but a def at a labelled line is still read: the AND is executed on every path, so fine). 3: lines 399-404. 4: line 410. 5: lines 405-408.

**Tried.**  p8.c (l2): 18 of 22 lines ran, answers agree with hosts. Walk limit of 16 gives 32 (safe).

**Open.**  Dest width: an AND whose dest is INT8/16 and mask larger than the width gives the larger bit count, which is safe (over-estimates).

## `bt_copied_before`

- hash: 4c9a1e81b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and adds the copy's dest width when `vr <- x` (plain ASSIGN) is in the same straight run before the test at `at`, with neither written since.

**Needs.**  1. `at` is not a jump target
2. no label, jump or JUMPIF between the copy and the test
3. x not redefined and vr not defined after the copy
4. the copy is an unannotated register-to-register ASSIGN (src1 not lval)
5. no operand-writing op names vr or x
6. the copy's width is recorded in w

**Checked by.**  1: line 427 (checked before each step, including at the test). 2: lines 427, 433. 3: lines 437-439. 4: lines 441-442. 5: line 435. 6: line 444.

**Tried.**  p3.c, p5.c, p8.c: 13 of 22 lines ran; return 1 line 444-445 was not reached by a program, so the copy-found path itself is not exercised by any of mine.

**Open.**  Dest width of the copy is added but not the width of src (an INT8 x copied into INT32 vr is a zero/sign extension: w records INT32 only if bt_width_add of x is done by the caller, which it is at line 548).

## `bt_same_compare`

- hash: d0ef54233f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when two compares have the same op and read the same operands: equal btype, equal immediates or the same scalar TEMP vreg, in each slot.

**Needs.**  1. same op, neither annotated
2. each slot has equal btype
3. immediates are equal, or both operands are the same plain TEMP
4. the TEMP is not redefined between the two compares (left to the callers)

**Checked by.**  1: line 455. 2: line 461. 3: lines 463-469. 4: bt_setif_twin_fact lines 498-499 and the walk in bt_twin_fact (not in this group, caller).

**Tried.**  p4.c (compare-exchange, loop recompare): lines 457-471 never ran; no program reached the true result.

**Open.**  Condition 4 for bt_twin_branch is left to its caller (line 628 on): the compare at the branch and the compare at J may be separated by a redefinition of the TEMP if two instructions carry the same TEMP number; TEMP numbers are single-def in the frontend so I could not build one.

## `bt_setif_twin_fact`

- hash: cf4cdfb0f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For `vr <- SETIF c` preceded by a compare the one at `setter` repeats, returns BT_CONST with *c = 1 (cc is c) or 0 (cc is the inverse of c).

**Needs.**  1. cc is valid and the setter is not a jump target
2. in the straight run between SETIF and the setter: no branch or label, no write to either compared TEMP, no write to vr other than the SETIF
3. the SETIF is unannotated, writes a scalar TEMP, is not a jump target, and follows its compare directly
4. that compare equals the setter's compare
5. SETIF's condition is cc or its inverse
6. width of vr recorded

**Checked by.**  1: line 485. 2: lines 493-499, 516. 3: lines 503-504. 4: line 504. 5: lines 506-512. 6: line 513.

**Tried.**  p1, p3, p5, p8 reach lines 487-500 only (18-19 of 35; p4.c, the cmpxchg program, did not run this function at all per the verdicts); the success path was not hit. o1.c (verifier) did not run it either.

**Open.**  Float compares (FCMP) are excluded by the callers' op test; flags of a SETIF with an unsigned inverse (0x92/0x93) rely on invert_cond_token being total, not read.

## `bt_branch_fact`

- hash: d66233483b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says what the JUMPIF at `jumpif` tells about TEMP vr on its taken or fall-through edge: BT_EQ or BT_NE with *c and *fitbits, or BT_CONST via the SETIF twin, else BT_UNKNOWN.

**Needs.**  1. the JUMPIF directly follows a CMP or TEST_ZERO and is not a jump target
2. the tested operand is a scalar TEMP
3. vr is that temp or a copy of it made earlier in the run
4. CMP's second operand is an immediate (c); TEST_ZERO gives c = 0
5. only EQ/NE tokens give a fact
6. widths of the compared temp and vr recorded; fitbits bounded by value_bits

**Checked by.**  1: lines 529-534. 2: line 536. 3: line 538 (bt_copied_before). 4: lines 549-551. 5: lines 554-558. 6: lines 548, 538, 552.

**Tried.**  p8.c: 22 of 28 lines. Lines 543-544 (twin path) and 558 not reached.

**Open.**  The taken-edge case is entered only when the JUMPIF's target is the edge's first instruction (caller line 699-702); the caller was not read.

## `bt_twin_branch`

- hash: 7e3718d532
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and sets *cc when the JUMPIF at br follows a compare that J's own test repeats, so on that edge J's flags satisfy *cc.

**Needs.**  1. the JUMPIF directly follows its compare and is not a jump target
2. that compare is CMP or TEST_ZERO and equals J's test (bt_same_compare)
3. *cc is a real condition
4. operands unchanged between the two compares (caller)

**Checked by.**  1: lines 567-569. 2: lines 570-572. 3: line 575. 4: caller only (line 628 loop); NOTHING here.

**Tried.**  p4.c reached 7 of 11 lines, never the success path.

**Open.**  Condition 4, as for bt_same_compare. invert_cond_token(tok) for an FP or unknown token returns < 0, which is caught by line 575.

## `bt_decide`

- hash: d6bf704291
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Given a fact on the tested register (BT_SETIF, BT_CONST, BT_EQ, BT_NE) and the widths it passed through, returns which successor J takes (1, 0, 2 for the SETIF case) or -1.

**Needs.**  1. an ordering compare is evaluated only when one 32-bit register holds exactly c
2. with mixed or narrow widths only equality that holds regardless of upper bits is decided
3. BT_CONST or BT_EQ with c small enough to survive any truncation or extension equals imm exactly
4. otherwise not-equal is claimed only when the low minbits differ
5. BT_NE decides J only for c == imm, and either all widths agree or c == 0 and the value fits in minbits

**Checked by.**  1: lines 771-775. 2: lines 776-780. 3: line 783 (note: for w->uniform and BT_EQ the test is c == imm in 32 bits, which assumes the compare read the same width on both sides). 4: lines 785-786. 5: lines 793-796.

**Tried.**  p2.c, p6.c, p8.c: 11-13 of 33 lines; the narrow BT_NE/BT_CONST arms (784-799) ran only partly. Programs mixing int/unsigned char/signed char (p3, p5, p6) agreed with the hosts on all inputs I printed, but p3, p5, p9 mostly did not reach bt_decide at all (parse fail 1024: the cast narrows through a non-ASSIGN op).

**Open.**  Line 783 `w->uniform && fact == BT_EQ`: a signed-char fact c = -1 with an unsigned J imm 255 on an 8-bit uniform width would give eq = false where the 8-bit values are equal. I could not build a program that reaches this arm with the two widths both INT8; not proved either way.

## `bt_succs`

- hash: 5cafdf564b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives the successor instruction indices of i for the liveness walk: jump target, jump target plus fall-through, none for returns, -1 for control the walk cannot follow.

**Needs.**  1. every op that leaves the straight line is covered
2. unknown control (computed goto, switch table, setjmp, asm) returns -1 so bt_live_at answers live

**Checked by.**  1: lines 810-829. 2: lines 822-829 (IJUMP, SWITCH_TABLE, LONGJMP, NL_*, SETJMP, INLINE_ASM).

**Tried.**  p2.c ran the JUMP case only; the -1 cases are conservative by construction.

**Open.**  A call to a noreturn function falls through (a superset, safe). Hidden entries need no handling here: the walk only goes forward from a known point.

## `bt_live_at`

- hash: a1a3b5a9e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when vr may be read on some path from `from` before a whole write kills it, or when the walk cannot follow control.

**Needs.**  1. every read of vr in slots 1-3 counts
2. a dest write is a kill only for the whole-register ops in the list with a non-lval dest
3. unknown control or an out-of-range target answers live
4. the epilogue (index >= n) reads no TEMP

**Checked by.**  1: line 858. 2: lines 859-866 (ops outside the list, an lval dest and RMW dests like BFI all answer 1). 3: lines 873-874, 883-884. 4: line 849; a RETURNVALUE reads src1, caught by 858.

**Tried.**  p2.c: 27 of 39 lines ran, answers agree. The kill path (861-866) was not reached.

**Open.**  Slot 0 read of a non-lval dest in an op not in the list is answered live, which is safe.

## `bt_flags_safe`

- hash: 47811eb3ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 0 when the code at s starts (skipping NOPs) with a reader of flags (JUMPIF, SETIF, SELECT); 1 once a flag setter or an unconditional jump comes first.

**Needs.**  1. any reader of flags missing from bt_reads_flags makes this unsafe
2. a setter missing from bt_sets_flags only makes it more conservative
3. a JUMP ends the scan: the target is assumed not to read the flags

**Checked by.**  1: bt_reads_flags lists JUMPIF, SETIF, SELECT (ADC_USE/SUBC_USE read carry, but only follow their GEN). 2: line 901. 3: NOTHING for a JUMP whose target reads flags.

**Tried.**  p2.c, p8.c: 8 and 9 of 11 lines; the reading arm (900) never ran.

**Open.**  Whether the frontend ever leaves flags live across a JUMP: I think not, no program tried.

## `bt_ins_cmp`

- hash: bfaec9f03f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  qsort comparator: orders inserts by `before`, then by `seq`.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  Not run by p1-p9, o1.c (each threaded function queued at most one insert). Rework 2026-12-10: rw1.c (two `if (x == C) {..} if (y == C)` joins on copies of one value in one function: two fall-through threads, two inserts, judged `same`, 4 of 5 lines; line 931, the `seq` tie-break, did not run since the two inserts had different `before`).

**Open.**  The equal-`before` tie-break (line 931): needs two inserts in front of one instruction (a SELECT join's block, or a fall-through edge with pad copies).

## `bt_needed_copies`

- hash: f45c85de55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns, in order, the subset of J's TEMP<-TEMP copies that the path into successor s still needs: those whose dest is live at s with no later copy redefining it, plus those whose dest a needed later copy reads.

**Needs.**  1. Every copy is a plain `TEMP <- TEMP` ASSIGN (no constant, no lval dest).
2. A copy is dropped only if its dest is dead at s, or is overwritten by a later copy of J, and no kept later copy reads it.
3. bt_live_at answers 'live' whenever unsure (kill only by whole writes, unknown successors, partial dests).
4. The kept copies keep J's order, so each still reads the value it read in J.
5. srcs[] cannot overflow (ncopies <= BT_MAX_COPIES).

**Checked by.**  1. branch_thread.c: bt_parse_join 292 (bt_copy, `c` const rejected, BT_MAX_COPIES)
2. 1108 `read_later || (!later_def && bt_live_at(...))`: the last def of each dest is tested with liveness; an earlier def is kept only if read_later
3. bt_live_at 861-866, 872-883 (conservative returns 1)
4. 1115-1118 emits in index order
5. 1111 and parse_join 292

**Tried.**  Reasoned over swaps, repeated dests and reads between defs: read_later over-keeps (a copy whose value a later redefinition hides is kept when a needed copy reads that vreg later) but never under-keeps. Programs p1-p5 in out/ (two joins sharing a successor, narrowing copies, fall-through successor) did not get any copy into the function (lines 1098-1112 not run), so nothing was exercised; the judge said same. ref.c runs 23 of 24 lines (not 1104), same.

**Open.**  Over-keeping is harmless (extra dead copy). A live-at-s check ignores uses made by pad copies of another join queued for the same s in this round; judged benign because each such copy is its own temp's single def, not demonstrated.

## `bt_copies_idempotent`

- hash: d998bb13ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff no copy of J reads (src1) a vreg that any copy of J writes, so running J's copies a second time changes nothing.

**Needs.**  1. Covers every copy and every dest of J, including a copy reading its own dest.
2. Idempotence of the full set implies idempotence of the needed subset that bt_needed_copies picks.
3. The caller applies it only where J's own fall-through runs into the pad (s == j.fall).

**Checked by.**  1. 1126-1131 double loop over all a, b (includes a == b)
2. subset of a set none of whose reads is written: reads unchanged, same result
3. branch_thread.c:1448 (s == j.fall ? idempotent : prev real is uncond)

**Tried.**  Not reached by p1-p5; ref.c (the existing regression) runs all 7 lines, same. Reasoned: with a source never written by a copy, re-running writes the same values.

**Open.**  Does not look at whether the source vregs are redefined between J's copies and s (nothing lies between them when s == j.fall except the JUMPIF).

## `bt_q_insert`

- hash: defb900c80
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a queued insertion (move or branch) in front of old index `before`, growing the array by doubling, with seq = queue order.

**Needs.**  1. Growth keeps earlier entries.
2. seq is unique and increasing so bt_ins_cmp keeps queue order within one `before`.

**Checked by.**  1. tcc_realloc 1162
2. 1166 seq = nins++

**Tried.**  Ran fully (13/13 lines) in p2-p5 without effect.

**Open.**  nothing

## `bt_q_pad`

- hash: fe0b942e10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Queues a retarget of old branch `jump` to the pad (instructions put in front of old index `pad`), ins = -1.

**Needs.**  1. Growth keeps entries.
2. `jump` is an old JUMP/JUMPIF index.

**Checked by.**  1. 1178-1179
2. callers: branch_thread.c:1523, bt_q_pad_ins

**Tried.**  Ran in ref.c (shared pad regression); no divergence.

**Open.**  nothing

## `bt_q_pad_ins`

- hash: 29325e966f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Queues a retarget of old branch `jump` to the instruction queued with seq `ins`.

**Needs.**  1. `ins` is the seq of an already queued insertion (first[side]).

**Checked by.**  1. bt_thread_select 1235 sets first[side] = qu->nins before inserting, and edges with used side always have it set (1223)

**Tried.**  Ran in ref.c; no divergence.

**Open.**  nothing

## `bt_q_select_move`

- hash: 714c36643b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Queues the move `d <- a` or `d <- b` taken from J's SELECT at slot 1 or 2.

**Needs.**  1. slot is 1 or 2 matching the side.
2. The SELECT operand in that slot is a vreg, IMM32 or SYMREF turned into an ASSIGN source; bt_apply_inserts copies it.

**Checked by.**  1. bt_thread_select 1238 `side ? 1 : 2`
2. bt_select_threadable (parse_join 336)

**Tried.**  Ran in ref.c; no divergence.

**Open.**  Whether bt_select_threadable admits every operand form the ASSIGN copy needs (belongs to that function).

## `bt_q_def`

- hash: 46937bc3ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records an old index of a threaded edge's constant move so it can be NOPed afterwards if dead.

**Needs.**  1. Growth keeps entries.
2. Index is an old index (renumbered by bt_apply_inserts).

**Checked by.**  1. 1206
2. bt_apply_inserts: defs[k] = BT_MAP(defs[k])

**Tried.**  Ran fully in p2-p5 and ref.c; no divergence.

**Open.**  nothing

## `bt_thread_select`

- hash: 0787c345bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For a SELECT join whose every edge is decided, queues in front of J one block per used side (J's copies, the chosen value's move, a jump past J), puts the fall-through side first, and retargets the other edges' branches to their side's block.

**Needs.**  1. Flags at J's successor are not read before being set (J's test is gone from the fall path).
2. The fall-through edge's side block comes first, and falls into J's position only for that edge.
3. Every edge's side was decided (0/1) and nedge is small.
4. The blocks do not share the insertion point with another join's pad copies.
5. All J's copies run in each block (not the needed subset), so non-idempotence is irrelevant: the block jumps past J.
6. No other edge lands on a NOP before the next instruction (jump goes to next_real[s]).

**Checked by.**  1. 1218 bt_flags_safe
2. 1224-1229 order[] from edge with end == start
3. caller 1479-1490 (`all`, BT_SELECT_MAX_EDGES)
4. caller 1442 and 1490 claim bits (regression bug_bt_select_shared_pad.c)
5. by construction 1236-1241
6. 1241 next_real[s]

**Tried.**  ref.c (existing regression) runs 19 of 25 lines with no difference. No new program of mine reached it.

**Open.**  Edge side values: edges with side 2 cannot occur here (r == 2 && is_select goes via twin). Not attacked further.

## `bt_state_init`

- hash: f91970a3c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates and fills BTState arrays: refs, ref_from, next_real (next non-NOP index, n and n+1 map to n), prev_real, seen, stack.

**Needs.**  1. Array sizes cover every index used (n+2 for next_real).
2. next_real/prev_real skip NOPs.

**Checked by.**  1. 1258-1263, 1265-1266
2. 1267-1274

**Tried.**  Runs on every function with branches; no divergence.

**Open.**  ref_from, malloc'd not zeroed, is only read where refs[t] > 0.

## `bt_state_free`

- hash: e908df188c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the arrays bt_state_init allocated.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types: frees all six pointers (refs, ref_from, next_real, prev_real, seen, stack).

**Tried.**  trivial

**Open.**  nothing

## `ra_thread_known_branches`

- hash: ab51b16199
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Entry point: skips functions with computed goto labels, asm goto, setjmp-like ops, IJUMP, fewer than 4 instructions, or returns_twice calls; otherwise runs bt_run up to 3 rounds and returns the number of threaded edges.

**Needs.**  1. No hidden entry into a block (label address, asm goto, setjmp re-entry, IJUMP).
2. Rounds stop when one changes nothing.
3. The return value is nonzero only if the IR changed (the caller rebuilds the CFG).

**Checked by.**  1. 1595-1603 plus tcc_ir_calls_returns_twice
2. 1608-1610
3. bt_run returns `threaded`, incremented only with a queued rewrite

**Tried.**  Did not run guards 1597/1602 in my programs; asm goto/label guards are covered by regression tests bug_asm_goto_select_join.c, bug_ra_branch_thread_asm_goto_label.c.

**Open.**  LONGJMP/NL_LONGJMP are not in the skip list (bt_is_uncond treats them as terminators); BT_STATS atexit not examined. Open report ra-branch-thread-stale-frame-scope-end.md concerns the file's insertions (bt_apply_inserts), not these functions.

## `bt_parse_join`

- hash: 2e53f81e9c
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Parses a join block starting at `start` into a `BTJoin` (zero or more register-to-register scalar `TEMP` copies, a `TEST_ZERO`/`CMP` test, and a `JUMPIF` or threadable `SELECT`) and traces the tested operand back through `J`'s copies to `J`'s entry.

**Needs.**
1. No jump or switch target lands inside `J` after `start` (including on `J`'s final `JUMPIF`/`SELECT`).
2. Every instruction in `J` before the test is an unannotated register-to-register `ASSIGN` between 8/16/32-bit `TEMP`s, within `BT_MAX_COPIES`.
3. The test is an unannotated `TEST_ZERO x` or `CMP x, #imm` or `CMP x, y` where `x` (and `y` if present) is a scalar 8/16/32-bit `TEMP`.
4. The branch `ji` immediately following the test is a `JUMPIF` with in-bounds `taken` target or a `bt_select_threadable` `SELECT`.
5. `j->twin_ok` is true only if none of `J`'s copies defines `j->x` or `j->y`.
6. Backward tracing of `j->tested` through `J`'s copies updates `j->tested`, `j->minbits`, and `j->uniform` accurately for every copy defining `j->tested`.
7. `j->taken` and `j->fall` identify the actual next-real successor instructions (not a `NOP` immediately preceding `j->start`) so `bt_run` cannot treat a self-loop through a leading `NOP` as an external target.
8. Signedness (`is_unsigned`) differences across `J`'s copies or `SELECT` operands do not change the test outcome.
9. No untracked entry (`IJUMP`, `&&label`, `asm goto`, `setjmp`) or uncounted `SWITCH_TABLE` target enters `J`.

**Checked by.**
1. `284` (`i != start && st->refs[i]`) and `329` (`st->refs[ji]`).
2. `290-305` (`j->ncopies >= BT_MAX_COPIES || !bt_copy(ir, q, &d, &s, &k, &c) || c`, where `bt_copy` at `199-217` checks `!bt_annotated` and `bt_scalar_temp`).
3. `306-310` (`TEST_ZERO`/`CMP`, `bt_scalar_temp(x)`), `314-321` (if `CMP` non-imm `src2`, `bt_scalar_temp(y) && !bt_annotated(ir, q)`). **NOTHING** checks `bt_annotated(ir, q)` when `q` is `TEST_ZERO x` or `CMP x, #imm` (`308-321`).
4. `328-349` (`bt_select_threadable` at `261-270`, or `jq->op == TCCIR_OP_JUMPIF` and `0 <= j->taken <= st->n`).
5. `351-357` (`bt_defines(ir, cq, j->x) || (j->y >= 0 && bt_defines(ir, cq, j->y))`).
6. `359-371` (`bt_defines(ir, q, j->tested)`, `bt_width_add` on dest and src1, `j->tested = src1`).
7. **NOTHING** (`339, 346-347` store raw `ji + 1` and `tcc_ir_op_dest_imm(ir, jq)` without normalizing via `st->next_real[]`).
8. **NOTHING** (`bt_width_add` at `181-188` and `bt_select_threadable` at `261-270` do not track `is_unsigned`).
9. `ra_thread_known_branches` (`1595-1603`: rejects `func_has_label_addr`, `func_has_asm_goto`, `tcc_ir_calls_returns_twice`, `IJUMP`, `NL_SETJMP`, `SETJMP`) and `bt_run` (`1310-1325`: counts `SWITCH_TABLE` targets into `st->refs[]`).

**Tried.**
- `p1_bt_join_select.c`, `p5_bt_temps_twin.c`, `p6_bt_setif_uncond.c`, `p9_bt_selfloop_nop.c`, `p10_bt_narrow_signed.c`, `p13_bt_coverage_1.c`, `p18_loop_nop_select.c`, `p19_nop_loop_exit_sink.c`, `p20_bt_writes_mismatch.c` (all `same`): exercised joins with 0..4 copies, `>4` copy rejection, `CMP x, #imm`, `CMP x, y`, `TEST_ZERO`, `JUMPIF`, `SELECT`, non-threadable 64-bit/double `SELECT`, `SETIF` after `CMP`, narrow `int8_t`/`uint8_t` with spill pressure, and loop-header joins with non-idempotent copies; no miscompile observed (backend does not annotate `TEST_ZERO` or `CMP x, #imm`, and C casts between `uint8_t`/`int8_t` emit `SBFX`/`ZEXT` rather than `ASSIGN`).

**Open.**
Open report in the same file (`ra-branch-thread-stale-frame-scope-end.md`) is in `bt_apply_inserts` (frame scope indices), not `bt_parse_join`. Uncovered lines `296-299` (`bt_debug_on()`), `319` (annotated/non-temp `y` rejection), `330` (`st->refs[ji]`), `350` (out-of-range `taken`).

## `bt_twin_fact`

- hash: 582349f9d6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Determines whether `J`'s compare outcome on an incoming edge ending at `end` is fixed (`1` taken / `SELECT` `src1`, `0` not taken / `SELECT` `src2`, `-1` unknown) by walking backward to a dominating `JUMPIF` whose preceding compare reads the same operands without intervening writes.

**Needs.**
1. `J`'s own copies do not overwrite `j->x` or `j->y` (`j->twin_ok`).
2. The backward walk stays within a bounded step count and never crosses an untracked entry, multi-predecessor join, or unconditional non-`JUMP` instruction.
3. No instruction along the walked path modifies `j->x` or `j->y` (directly via `dest`, via `bt_writes_operands`, via `INLINE_ASM`/`ASM_OUTPUT`/`SETJMP`/`SWITCH_LOAD`, or indirectly via pointers/calls/aliases).
4. The matching branch `br` has no jump target landing between its `setter` compare and `br` (`!st->refs[br]`), and `setter` is an unannotated `CMP`/`TEST_ZERO` reading the exact same `btype` and constant/register operands as `j->test_idx`.
5. `j->tok` and `cc` use the same condition-token polarity for both `JUMPIF` and `SELECT` (`1` = `j->tok` true, `0` = `invert_cond_token(j->tok)` true).
6. In-place mutations made by earlier joins in the same `bt_run` round do not invalidate `bt_twin_fact`'s view of `setter` or `br`'s condition token.

**Checked by.**
1. `588` (`if (!j->twin_ok) return -1;`).
2. `602` (`BT_MAX_WALK`), `609-610`, `613-626` (`walked > 0 && st->refs[at]` requires `prev_uncond && st->refs[at] == 1`), `636-637`, `641-644` (`bt_is_uncond`, `SWITCH_LOAD`, `SETJMP`, `NL_SETJMP`, `INLINE_ASM`, `ASM_INPUT`, `ASM_OUTPUT`), and `ra_thread_known_branches` (`1595-1603`: no `IJUMP`/`&&label`/`asm goto`/`returns_twice`/`SETJMP`).
3. `645-648` (`bt_defines`, `bt_writes_operands && bt_names`) plus `bt_parse_join` (`309, 318`: `j->x` and `j->y` are non-lval, non-local, non-llocal scalar `TEMP`s, which cannot have their address taken or be modified by calls/stores). **NOTHING** checks `is_unsigned` differences between `setter` and `j->test_idx` in `bt_same_compare` (`461` checks `btype` only).
4. `bt_twin_branch` (`564-576`: `!st->refs[br]`, `setter = st->prev_real[br - 1]`, `bt_same_compare` at `452-472` checks `!bt_annotated` on both, `btype`, and equal imm or `TEMP` vreg).
5. `655-659` (`j->tok == cc` -> `1`, `j->tok == invert_cond_token(cc)` -> `0`) and `bt_thread_select` (`1238`: `side ? 1 : 2` selects `src1` on `1`, `src2` on `0`).
6. **NOTHING** (`bt_run` at `1525, 1529` mutates jump targets and NOPs dead `SETIF` chains in-place, leaving `setter` compares and `JUMPIF` condition tokens intact).

**Tried.**
- `p5_bt_temps_twin.c`, `p7_bt_writes_ops.c`, `p13_bt_coverage_1.c`, `p15_bt_pcc_extra.c`, `p20_bt_writes_mismatch.c`, `p21_extra_edges.c` (all `same`): covered `CMP x, y`, inverted condition tokens, non-matching tokens (`<=` vs `==`), `!j->twin_ok`, multi-predecessor mid-walk joins, and inline asm; no miscompile observed.

**Open.**
Uncovered defensive/unreachable lines `610` (`at <= 0`), `623` (`prev_uncond` on non-ref), `637` (`JUMP` with `!taken`), `644` (`INLINE_ASM` etc.), `648` (`bt_writes_operands` naming `x`/`y`), `654` (`cc < 0`).

## `bt_edge_fact`

- hash: 1b44996a67
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Walks backward from edge `end` along straight-line code (and across at most one unconditional jump into a single-`JUMPIF`-entered block) to determine whether `vr` is a constant (`BT_CONST`), equal/not-equal to a constant (`BT_EQ`/`BT_NE`), or a fresh `SETIF` result (`BT_SETIF`), tracking operand widths in `w` and `fitbits`.

**Needs.**
1. The walk does not cross untracked control flow, joins with `>= 2` predecessors, `SWITCH_LOAD`, `SETJMP`/`NL_SETJMP`, or `BT_MAX_WALK` steps.
2. Any instruction defining `vr` along the walk is an unannotated `bt_copy` (constant or scalar `TEMP` copy), and no non-defining instruction modifies `vr` via `bt_writes_operands`.
3. Every width along the `vr` copy chain is accumulated into `w` so `bt_decide` never folds a narrow/non-uniform comparison unsafely, and `is_unsigned` differences on equal-width narrow copies do not alter register/spill values.
4. For `BT_SETIF`, no instruction between the `SETIF` and `end` modifies CPU flags or has a jump target on the `SETIF`, `setter` immediately precedes `SETIF` as a `CMP`/`TEST_ZERO`, and the caller ensures `SETIF` (and `chain[]`) results are dead past `J` before NOPing them.
5. Crossing `bt_is_uncond` requires `first = st->next_real[i + 1] <= end` with `st->refs[first] == 1` from a `JUMPIF` (`from`), and delegates soundly to `bt_branch_fact`.
6. When `vr` is traced back to `JUMPIF`, `bt_branch_fact` (and `bt_copied_before` / `bt_setif_twin_fact` / `bt_value_bits`) returns a sound fact and `fitbits`.

**Checked by.**
1. `672, 706-707, 737, 741-742, 745`, `ra_thread_known_branches` (`1595-1603`), and `bt_run` (`1310-1325`).
2. `708-725` (`bt_defines`, `bt_copy`), `734-735` (`bt_writes_operands && bt_names`).
3. `718, 724` (`bt_width_add` on `dest` and `src1`). **NOTHING** checks `is_unsigned` mismatches (`bt_decide` at `783` accepts `w->uniform && fact == BT_EQ` for narrow widths).
4. `680-692` (`*nchain >= 0` cleared at `733` on any non-defining instruction, `!st->refs[i]`, `!bt_annotated`, `setter = st->prev_real[i - 1]` is `CMP`/`TEST_ZERO`, `invert_cond_token(*c) >= 0`, `bt_scalar_temp(dest)`), and caller `bt_run` (`1460-1474`).
5. `693-702` (`first > end || st->refs[first] != 1`, `ir->compact_instructions[from].op != TCCIR_OP_JUMPIF`, `bt_branch_fact`).
6. `702, 705` (`bt_branch_fact` at `525-559`).

**Tried.**
- `p6_bt_setif_uncond.c`, `p10_bt_narrow_signed.c`, `p13_bt_coverage_1.c`, `p14_bt_coverage_2.c`, `p16_bt_narrow_edge.c`, `p17_calls_empty_multi.c`, `p20_bt_writes_mismatch.c` (all `same`): covered `BT_CONST`, `BT_EQ`, `BT_NE` with `AND #255` (`fitbits`), `BT_SETIF` with 0..4 and `>4` copies, `bt_is_uncond` single-pred and multi-pred rejection, `SWITCH_LOAD` rejection, `BT_MAX_WALK` cap, and `st->refs[i]` join stop; no miscompile observed.

**Open.**
Uncovered defensive/edge lines `673` (`end == 0`), `701` (`ref_from` not `JUMPIF`), `715` (`bt_stats_on()`), `735` (`bt_writes_operands` naming `vr`), `738` (`i == 0`).
