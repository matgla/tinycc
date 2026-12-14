# source/ir/regalloc_post.c

## `ra_copy_propagate`

- hash: ade84bd2b3
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For `dst = src` (ASSIGN, or a full-width register LOAD copy) with dst a temp and src a temp or register-resident VAR, rewrites every read of dst to src and NOPs the copy, when src's register provably still holds the value over all reads.

**Needs.**
1. Op is a real register copy: no deref through a vreg, no memory/lval sides, equal btype, full width.
2. dst has exactly one definition (the copy); src and dst each have exactly one LS interval.
3. dst is a TEMP, src a TEMP or VAR; no addrtaken, no phi-pinned dst, no co_member dst.
4. src and dst agree in register class and pair-ness (including IR-level allocation, no half spilled/unset, offset 0); src is in a real register, not stack-located.
5. Every read of dst is after the copy and in an op that tolerates a different register.
6. src's interval covers the copy and the last read.
7. No other interval takes src's registers between the copy and the last read.
8. src is not redefined between the copy and the last read (for a VAR src, any write incl. lval).
9. src is not redefined after the last read while a back-edge re-reaches a read without re-running the copy (copy outside a loop, reads and src write inside it).
10. Reads at k>i are really reached through the copy (no entry that skips it).
11. Every operand slot naming dst is rewritten (src1, src2) and MAC accumulators/other slots are excluded (UMULL, MLA etc. in the unredirectable list).

**Checked by.**
1. 840-850 (deref_through_reg, is_llocal, is_sym, dbt==sbt), 852.
2. 977-978 (any other dest write sets ok=0), 876-879 (single interval).
3. 866-869, 907-911, 929.
4. 881-883, 898-906, 919-957.
5. 991 (k<i) and 991 ra_cp_use_is_redirectable (list at 672-707).
6. 964, 1002.
7. 1005 (ra_cp_src_regs_clobbered).
8. 1008-1021 (linear order only).
9. NOTHING (the redefinition scan and the clobber scan are linear in instruction index; no back-edge handling).
10. NOTHING (relies on dst having a single def and the IR not reading an uninitialised temp).
11. 1030-1041 only src1/src2; the MAC accumulator read counted at 985 but not rewritten at 1030-1041 (guarded only because MAC ops are all in the unredirectable list, 690-703, and FMA ops at 693-695; accumulator-bearing ops are all listed).

**Tried.**
9. a1.c f/g/h, a2.c, a3.c, c1-c3, d1, d2: loops with a VAR copied before and rewritten in the loop; same or the copy never reached 1043.  b1.c is a hit but the fault is ssa:target_gens (report: mla-fuse-reads-redefined-param.md), not this function.
10. c4.c g/h, d1.c h: diamond/switch joins with copy on one arm: same (copy filtered before 1002).
11. e1.c, d1.c f: 64-bit punned copies with spilled dst: same.

**Open.**  Weak: in about 20 programs the rewrite (lines 1005-1044) never ran; every copy was dropped earlier by 1002-1003 (src interval ends before the last read) or by earlier IR passes, so conditions 7-9 and 11 are untested in practice.  Condition 9 needs a copy outside a loop whose source VAR is written in the loop after the last read; I could not produce such IR (temps of that shape only come from inlined bindings, which cannot write the caller's VAR).  Lines 1-797 of the file not reviewed.
- 2026-12-04 (Claude Opus 5.5): `mla-fuse-reads-redefined-param.md` closed: fixed by 5ffb81b194 + 28127fd023; its test 991_mla_fuse_redefined_param.c, 991_addr_taken_param_written_through_pointer.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `ra_load_postinc_fuse`

- hash: 490973007b
- status: draft
- report: postinc-fuse-ignores-label-address.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Post-RA, folds `D <- *P` (or `*P <- V`) plus a later `P <- P + #k` (in-place, split `T<-P+k; P<-T`, T in P's register, or via a
copy S of P) into one LOAD_POSTINC / STORE_POSTINC quad and NOPs the add.

**Needs.**
1. P is a real (non-spilled) register vreg dereferenced plainly (no local/sym/complex form), value is a vreg of the same width, signedness, 8/16/32 bit.
2. The access and the add lie in one straight-line region: no entry (jump target of any kind: jump, switch, computed goto, asm goto) and no exit between them.
3. Nothing between them reads or writes P (any operand, MAC accumulator, FUNCPARAMVAL of a later call, inline asm).
4. The add is `P + #k`, 1 <= k <= 255, and its result really is the new P (same vreg, or T proved to live only j..m, or sharing P's register with P dead).
5. Copy form: P dies at the access, S is untouched between, S's register is P's.
6. Value register differs from P's register (writeback to the same register is unpredictable).
7. The pass-disable flags and optimize level gate it; x86 never fuses.

**Checked by.**
1. 1601-1603, 1608, 1619-1628, 1635-1640.
2. 1655 (is_jump_target), 1661-1665 (jumps, returns, asm). Computed-goto labels carry no is_jump_target: NOTHING for label-address entries (bug).
3. 1781-1835 (dest/src1/src2/accum, call param walk back); asm by 1664.
4. 1670-1674, 1695-1699 (interval start/end), 1717-1720 (same register, INT32), 1740-1742.
5. 1747-1768.
6. pv != dv (1628) by vreg; by register only through live ranges (P live after the access in forms 1-2; S live across in form 3).
7. 1570-1581.

**Tried.**
- Walks with *p, p++ at 8/16/32 bit, signed/unsigned, volatile, calls with *p args, p stored out, conditional bump, do-while: all "same" (a1-a4, b1, c2).
- Asm goto into the window (b1 h), switch case label inside the window (b1 sw): correct.
- Asm reading P between access and add (c2 g): correct, asm ends the window.
- Computed-goto label between access and add (hit_f.c, hit_st.c, b1 g): HIT, see report.

**Open.**  The assign-split form (1685-1706), the T-in-P's-register form (1713-1720) and the copy form (1733-1773) never ran in any
program of mine ("not run" in every judge line): attacked by no program. Reached only by the loop shapes of IV strength reduction.
Operand 4 of an indexed op and of SELECT was read as scale/cond code, not looked at further. Whether unpredictable `ldr D,[D],#k`
can occur (value register equal to P's) was argued from live ranges only.

## `ra_redundant_reload_elim`

- hash: 7c5a2e4d91
- status: draft
- report: ra-reload-elim-ignores-label-address.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  At -O1+, after register allocation, NOPs a LOAD of a frame slot into the registers that already hold the value of the last STORE to that slot (union punning), and pins both vregs.

**Needs.**
1. Every entry to the load's instruction comes through the store with no write to the slot or the registers in between (no other entry: labels, switch targets, IJUMP targets, setjmp landings).
2. No op between store and load writes the registers other than through its IR destination (calls, helpers, block copy, asm, switch dispatch, writeback).
3. No op between them writes the slot other than a decoded STORE (pointer stores, struct copy, sub-word store, callee through an escaped address).
4. The store and load have the same exact width (4 or 8), neither is volatile, value is a plain register (not lval, not VFP, not half-spilled).
5. Dest registers equal the tracked registers, with the same pair shape.
6. The registers stay unused by the encoder's scratch pickers over [store, load] (reserve_regs).
7. A destination whose registers are unknown invalidates everything.

**Checked by.**
1. line 259 for jump targets only; address-taken labels (goto *p) are NOT marked: NOTHING (reported)
2. lines 266, 188-210 (deny by default on hazards, implicit calls, r12 switch ops, dest lval); line 371-383 for dest writes
3. lines 312-342 (overlap invalidation, sub-word over-cover, unknown store clears), 364; escaped list 339-342 (redundant but harmless)
4. lines 345-347, 277, 282-283, 287-288, ra_rl_operand_regs 105-107
5. lines 282-283, 290
6. line 292 (ra_rl_reserve_regs)
7. lines 383-387

**Tried.**
- Condition 1: label reached by `goto *tab[j]` after a store of another value (out/d1.c): hit, new bug. Same shape with float/unsigned (out/d2.c): same, the pass did not fire. Switch with `goto join` into a punned slot (out/d3.c): same, did not fire.
- Condition 1 with sl_forward on (out/a2.c, b1.c, b2.c): a2 hit is the known sl-forward-computed-goto-label bug, the pass not responsible (still wrong with ra:reload_elim disabled).
- Conditions 2, 3, 6: existing tests bug_ra_reload_elim_* cover them; my out/a1.c, a3.c, c2.c (union punning, sub-word byte stores through union) ran the pass with no difference.

**Open.**
- asm goto targets and SWITCH_TABLE case targets not attacked (needs a firing shape; d3 did not reach lines 276-292).
- Condition 6 (scratch reservation against encoder temporaries) and the codegen-side behaviour of phi_pinned were only read, not attacked.
- Elimination lines 276-292 ran only in out/c2.c and d1.c; coverage of the removal is thin.

## `ra_retarget_producer`

- hash: 7712503afd
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For `P: sv = op ...; i: dv = sv` (both temps, adjacent), makes P write dv, NOPs the copy, and redirects later reads of sv (below the copy) to dv.

**Needs.**
1. Control cannot enter between P and the copy (copy and any NOP between not a jump target; no branch/asm-goto label/computed jump to the copy).
2. sv is defined only at P, and read only below the copy, inside dv's range, by redirectable ops (no read in src1/src2/accum/pinned ops, none as a dest/store address).
3. dv is not redefined in (i, last_use]; any other def of dv elsewhere is harmless (start==i) or absent (start<d).
4. dv's registers are free over [P, max(sv end, i)] (no other live vreg claims them, incl. P's own operands).
5. Widths/btypes of P's dest, copy dest and src agree; both single-interval, register resident, same class, same pair-ness, not addrtaken/co_member.
6. LS interval registers equal what codegen reads from the IR-level allocation (dv's allocation.r0/r1 == dst_iv r0/r1).
7. Producer op writes a freely choosable plain dest register (allow list).
8. dv not phi-pinned (only sv checked).
9. NOP jump-target flags (is_jump_target) are accurate for NOP slots between P and the copy.

**Checked by.**
1. 1241 (copy flag), 1271 (NOP flag), 1409-1417 (direct branch scan; NOP slots between P and copy only by flag)
2. 1418-1431
3. 1441-1449, 1362-1368
4. 1381-1383 + ra_rp_dst_regs_busy
5. 1248, 1284, 1291-1316
6. NOTHING (1334-1343 checks flags and offset only, not that r0/r1 equal the LS values)
7. 1276 ra_rp_def_is_retargetable
8. NOTHING (dst_li->phi_pinned never read; only src_li at 1332). Busy check probably covers it.
9. NOTHING (flag trusted)

**Tried.**
- 6: not tried directly, no way found to desync LS vs IR allocation.
- 8: 20 programs (loop rotation, phi-like merges, 64-bit pairs) gave no phi-pinned dst candidate that reached the rewrite.
- 9: no C shape found that leaves a stale flag on a NOP between the producer and copy.
- Programs a1-a4, b1-b4, c1-c4, d1-d4, e1-e4, g1-g4 in out/: all "same". Only b3 f(u64 loop with `last = t` read after the loop), d3, e1, e2 reached the rewrite (line 1453-1471); the rest stop at 1316 (co_member: graph coalescing already removed the copy) or earlier.

**Open.**  Weak: the rewrite ran in only ~4 of 24 programs, all the same 64-bit loop shape (dst start == copy, 1358 branch not taken). The `dst_iv->start < d` branch (1360-1368, rotated induction step) never ran. Conditions 6, 8, 9 untested. No bug found, no known bug met.

## `tcc_ir_move_coalescing`

- hash: e2b1afd3c0
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Runs the post-RA copy passes (copy propagate, producer retarget, reload and dead-store elim), then for each remaining ASSIGN
(or register-to-register LOAD) `dst = src` reassigns dst onto src's register (forward, src dies here) or src onto dst's register (reverse,
src = f(dst) loop-carried phi shape) and patches live_regs_by_instruction; returns the count of changes.

**Needs.**
1. Both intervals sit in a real register, unspilled (not PREG_NONE/SPILLED, stack_location 0).
2. Neither interval is a graph-coalesce class member or phi_pinned.
3. Narrow loads are not treated as copies (width_safe, dest_bt == src_bt, 32/64-bit or FUNC only).
4. Forward: src dies at i; src_reg is free in [i+1, dst.end] (except the two-address k == dst.end case) and in [dst.start, i).
5. Forward/reverse: an interval that crosses a call only gets a callee-saved register.
6. Reverse: src is defined directly from dst (src1 of its def is dst), single def at src.start.
7. Reverse: src is not redefined in (i, dst.end]; dst is not redefined while src is still live (i, src.end] (except at src.end reading src).
8. Reverse: dst is not read at all between src's def and the ASSIGN, by any kind of read: src1/src2/accum/lval dest, and the deferred
   read of a FUNCPARAMVAL at its CALL.
9. Reverse: no jump, switch, asm goto leaves [src.def, ASSIGN].
10. Reverse: dest_reg is held by nobody else but dst inside src's range (identity, not position).
11. Instruction order is the execution order: ranges [a, b] by index stand for what runs between a and b (back edges).
12. old register's bit is cleared only where no other interval holds it.

**Checked by.**
1. 1991-1993 (and 1949-1950 for the LOAD form).
2. 1998 (co_member), 2009-2013 (phi_pinned).
3. 1935-1939.
4. 2017, 2023-2062.
5. 2019-2020, 2101-2102.
6. 2111-2115.
7. 2119-2133, 2146-2169.
8. 2174-2190 for src1/src2/dest-lval/accum seen at instructions in (def, ASSIGN). The deferred PARAM-to-CALL read: NOTHING
   (a PARAM before the def and its CALL after it are both outside what the scan sees). Backing it up is ra_safe_loop_phi_coalesce in the scan,
   which has the same hole: known bug deferred-param-loop-phi-coalesce.md.
9. 2200-2211.
10. 2219-2229.
11. NOTHING (all range scans are linear index ranges; loops are covered only through the jump-target test in 2206-2209).
12. 2235-2246.

**Tried.**
- 8 deferred PARAM read: out/a1.c, out/b3.c, out/e3.c are "hit" (wrong at -O1/-O2/-Os, irexec says regalloc) but they are the known bug
  deferred-param-loop-phi-coalesce.md; the scan already shares the register, so this function hits `src_iv->r0 == dst_iv->r0` (1994) and
  does nothing. I could not show that the reverse path (2232-2253) itself ever commits: no program of 40 reached it.
- Fibonacci/rotation phi, call results copied, 64-bit, register-pressure rotation, do-while with two updates, nested conditional phi
  (a2, a3, b1-b4, c1-c4, d1-d4, e1, e2, e4): same or missed.
- 7 redefinition-of-dest and 9 control escape: e1 (loop with if/else after the call) ran lines 2146-2212 without a difference.

**Open.**
- Weak: the commit lines of both directions mostly did not run (forward 2063-2082 and reverse 2230-2253 never in my programs); the
  scan and graph coalescing take almost all copies first. Nothing here proves 4, 7, 10, 12.
- Whether the reverse path would reproduce the deferred-PARAM bug when the scan declines is unknown; only a shape the scan does not
  pre-share could show it (not found).
- Not reviewed: the helpers ra_copy_propagate, ra_retarget_producer, ra_redundant_reload_elim, ra_dead_frame_store_elim, ra_load_postinc_fuse
  (separate functions).
- The forward two-address relaxation (2033-2052) only checks that some interval starts at k in src_reg, not that it is the result of kq.

## `ra_dead_frame_store_elim`

- hash: 6026c49437
- status: draft
- report: sl-forward-fp-entry-survives-partial-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  After allocation, at -O1 and above, turns into NOP each non-volatile plain STORE to a frame slot whose bytes no instruction in the function reads, or that runs straight to a return without being read; returns the count.

**Needs.**
1. Every read of the bytes is an operand that `ra_dfs_is_slot` accepts (not a VAR/PARAM vreg operand sharing the slot, nor an implicit frame read).
2. No slot address leaves the named operands (pointer, call, LEA with an lvalue operand).
3. Inline asm, setjmp, VLA and static chain cannot read a slot unseen.
4. Each recorded read covers exactly the bytes accessed (indexed, post-increment, complex, struct).
5. All operands of every instruction are visited (up to the MAC accumulator).
6. The removed store is not volatile.
7. A full read table does not drop reads.
8. On the straight-line path, no instruction before the return transfers control to a reader or reads the slot implicitly (including a call with a result and no arguments).
9. The returned operand does not read the stored bytes.
10. The removed store has no effect besides writing the slot (its source is not a volatile or post-incrementing access).

**Checked by.**
1. NOTHING (line 449 accepts only vreg < 0)
2. 595 (relies on the address appearing with is_lval clear)
3. 564-573, 546
4. 581-583 with 595; 423 and 437 with 602
5. 585-590
6. 618
7. 602
8. 501-510 (line 508 accepts a FUNCCALLVAL; safe only through condition 2)
9. 490-495
10. NOTHING

**Tried.**
- 1: `*&x = v` on locals, register and stack parameters, with calls between (a1 f1-f4, f7; a3 f3, f6, f7): same for those functions.
- Union punning of a double/float through a partial store (a1 f6, b1, b5, b6): hit at -O1/-O2/-Os, fixed by `TCC_DISABLE_PASS=sl_forward`: sl-forward-fp-entry-survives-partial-store.md (not this function).
- 1: `va_arg` / `va_copy` (a3 f1, f2): same, but the removal loop hardly ran.
- 10: `volatile` local rewritten twice (c2 f1): same; a volatile or global source of a STORE to a dead slot was not tried.
- 2, 4: array and union members through pointers, punning of 1, 2, 4 and 8 bytes, complex (a2, c1, c3): same.
- 3, 8: library `setjmp`/`longjmp`, asm with a memory clobber (c2): same.

**Open.**
- Nested functions were not run: the host judge rejects them (clang).
- `asm goto`, `__builtin_apply`, `__builtin_frame_address` and the RA_DFS_MAX_READS overflow (line 603 never ran) were not tried.
- It was not established from the IR whether a VAR operand can share an offset with a vreg -1 store at this point (condition 1 is attacked, not guarded).
- "same" verdicts do not show that a store was removed in the attacked function; only the line counts of the whole program.

## `ra_count_copies_reaching_codegen`

- hash: 165f62b3e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Counts ASSIGN copies between non-lval vregs that codegen will still emit; only feeds a LOG_LS line (trivial, no rewrite depends on it).

**Needs.**  none beyond the types.

**Checked by.**  none (statistics only).

**Tried.**  Nothing; result is only logged.

**Open.**  unreachable: its only callers are inside if (TCC_LOG_LS) (ir/regalloc_post.c:1894-1896, 2268-2270); TCC_LOG_LS defaults to TCC_LOG_ALL, which is 0 unless the compiler is built with -DTCC_LOG_ALL=1 (support/log.h:36-38, 73-74): debug tracing only, compiled out of every judged build.

## `ra_rp_vreg_mentioned`

- hash: 0ab414a31b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 if some non-NOP instruction names vr as dest, src1, src2 or MAC accumulator.

**Needs.**  1. Every operand slot that can hold a vreg is looked at.
2. dest vregs compared as uint32 (-1 never equals a real vr).

**Checked by.**  1. NOTHING for the fourth slot of SELECT / LOAD_INDEXED / STORE_INDEXED (ra_vreg_mentions looks there, this does not). Harmless in practice: such a vreg is defined by an instruction, and a live index claim overlapping the window would also overlap the destination interval, which the allocator keeps in another register; a parameter used only as an index would have to end inside (d,i), which holds only NOPs.
2. line 1103.

**Tried.**  p1-p5, r1, r2 never reached it (see ra_rp_dst_regs_busy). Rework 3 2026-12-10: out/rw3c.c runs 14 of 19 lines, `same`: soft-float double ternaries with no call (`double z = c&1 ? x : y; o[0] = z;`), where the producer's operand (a pair) ends at the producer and the copy's destination, not crossing a call, takes the lowest free even pair -- that operand's -- so ra_rp_dst_regs_busy finds a register-sharing interval and asks this function, which finds the vreg mentioned as dest (line 1104) and the copy is kept. The src1/src2/MAC-accumulator returns (1107, 1110-1113) and the not-found return (1115) did not run.

**Open.**  The fourth-slot gap (Checked by 1) still has no program: it needs a phantom or index-only vreg in the window; the not-found path (a phantom interval of a deleted instruction, line 1115) was not produced.

## `ra_rp_dst_regs_busy`

- hash: 2505805a0e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: deciding

**Says.**  Returns 1 if another register-resident interval that overlaps [lo,hi], shares a register with keep, and whose vreg is still mentioned in the stream.

**Needs.**  1. keep->r0 is a real register.
2. Overlap test is not too narrow (inclusive bounds).
3. Register match does not miss a pair half.
4. Dropping an interval whose vreg is unmentioned is sound.

**Checked by.**  1. caller in regalloc_post.c (dst_iv->r0 range test before the call).
2. line 1143 (inclusive, conservative).
3. lines 1134-1135, 1147 (both halves compared).
4. NOTHING beyond ra_rp_vreg_mentioned missing the index slot of SELECT/indexed ops (see that card); compare ignores reg_type, only conservative.

**Tried.**  p1-p5, r1, r2 and a .text sweep of the corpus did not reach it. Rework 3 2026-12-10, worked back from the guards with the coverage compiler: 159 of the 161 copies p4.c brings to the guards are graph-coalesced (co_member, regalloc_post.c:1315; regalloc_phi.c:2298 merges INT/LLONG copy classes only), so the copy must be of another class: soft-float doubles (LS_REG_TYPE_DOUBLE_SOFT), whose ternary copies `T11 <-- T3; T5 <-- T11` (ASSIGN producer) reach line 1382. out/rw3a.c (double ternary chains across soft-float calls) and out/rw3b.c (the same reading doubles through a pointer) run 17 of 20 lines, `same` (no register-sharing interval: hits stays 0, the pass retargets the copies); out/rw3c.c (double ternaries with no call) runs 18 of 20 lines, `same`, with the hit at 1148 and the busy return at 1151-1152 (the destination took the pair of the producer's operand ending at the producer; the copy is kept). Line 1142 (keep itself or a spilled interval) did not run in rw3c.

**Open.**  Need 4 (an unmentioned phantom interval dropped) was not produced: every register-sharing interval seen was still mentioned. INT copies reach this only when the graph coalescer leaves them alone (Briggs pressure, density gate), not tried.

## `ra_rp_def_is_retargetable`

- hash: 0a782cd7bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allow list of ops whose destination register may be redirected.

**Needs.**  1. Every listed op writes only its dest, as one plain register write, with no fixed or read-back dest.
2. Width or pair handling is checked by the caller.

**Checked by.**  1. By inspection: ADD..SHR, UBFX, SBFX, ZEXT, SETIF, ASSIGN are plain; BFI, calls, UMULL, divisions, postinc excluded.
2. caller (btype and pair tests).

**Tried.**  p1.c, p2.c ran the function (6 of 6 / 4 of 6 lines), outputs agreed.

**Open.**  SETIF/ASSIGN-from-lval producers with multi-instruction lowerings not examined.

## `ra_vreg_mentions`

- hash: daa3bb6107
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Counts instructions that name vr in dest, src1, src2, MAC accumulator or the fourth slot of SELECT/indexed ops, and returns the index of the last non-lval def.

**Needs.**  1. All operand slots are scanned, so a count of 2 means exactly def + one use.
2. last_def is the real defining instruction.

**Checked by.**  1. lines 1545-1559; an instruction naming vr twice counts once, so count 2 can also mean a single instruction using it twice; the caller also requires pdef>=0 and pdef<i.
2. line 1548 (lval dest excluded).

**Tried.**  Not reached by p1.c/p2.c (post-inc fusion not triggered). out/p5.c (copy of tests/ir_tests/467_scaled_deref_ptr_walk_postinc.c): 20/22 lines (1552, 1558 not), same at every level.

**Open.**  A store `*P = P` (hit counted once) makes count 2 ambiguous; not tried.

## `ra_asm_goto_label_in`

- hash: b48a05eb0c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any asm-goto label of q lies inside (or, if !inside, outside) [lo,hi].

**Needs.**  1. tcc_ir_asm_goto_target enumerates all labels and returns -1 only at the end (label index → insn index).
2. Non-asm ops give no labels (-1 at k=0).

**Checked by.**  1. asm.c: tcc_ir_asm_goto_target (bounds-checks id and label; label_insn may return -1 for an unresolved label, which ends the scan early — callee, not here).
2. asm.c: op == INLINE_ASM test.

**Tried.**  out/v3.c (verification, Opus; stated output, ARM asm goto with a register copy before the asm and a loop exit through a label): same, 3 of 5 lines ran (lines 34-35, a label inside/outside the window, not reached).

**Open.**  Early stop if a label resolves to -1 mid-list was not examined; no program put an asm goto label inside a copy's window (lines 34-35).

## `ra_alloc_half_unset`

- hash: 32af2aef0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the half is the all-ones sentinel (low five bits all set).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ra_alloc_half_spilled`

- hash: a3acb19f72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the half names a register and has the spill bit.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ra_rl_slot_offset`

- hash: ee569fea0d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recognises a direct non-lval-less StackLoc[off] memory operand and returns its offset.

**Needs.**  1. Operand is a plain frame slot, not llocal/sym/Addr form.
2. vreg is exactly -1 (no named variable/temp aliasing).
3. is_lval set.

**Checked by.**  1. line 85. 2-3. lines 87-88.

**Tried.**  none

**Open.**  a1.c (slot store/reload with intervening sub-word write through pointer) judged same; lines 86-88 early-outs not reached.

## `ra_rl_operand_regs`

- hash: 39b7128a12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the core registers (r0, r1 or -1) a register operand lives in, or 0 if spilled, VFP, offset-allocated or unallocated.

**Needs.**  1. Valid vreg with an interval.
2. Interval is not stack-offset allocated.
3. No VFP halves.
4. No spilled half.
5. r0 half allocated; r1 half unset gives -1.

**Checked by.**  1. 97-101. 2. 100. 3. 105. 4. 107. 5. 111, 114.

**Tried.**  none

**Open.**  a1.c/a2.c ran 14-15 of 18 lines; VFP and unset-r0 paths not reached (hard-float not available in test).

## `ra_rl_exact_width`

- hash: ca87ca06ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a btype to the byte count of an access that moves the register's exact contents (4 or 8, else 0).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ra_rl_reserve_regs`

- hash: 98b2d97ce6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the bits of r0/r1 in live_regs_by_instruction over [lo,hi] so the encoder's scratch pickers avoid them.

**Needs.**  1. Table exists and window within its size.
2. Registers are real core regs (< 32).
3. Reservation covers every instruction between def and the dropped load.

**Checked by.**  1. 160, 162, 164. 2. caller passes values from ra_rl_operand_regs (masked to 5 bits, never 31). 3. loop covers lo..hi inclusive.

**Tried.**  out/v5.c (verification, Opus; union double/uint64 punning read back through inlined accessors): same, 8 of 10 lines ran.

**Open.**  a1.c did not reach it (no drop happened); the missing live_regs table (161) not reached.

## `ra_rl_op_keeps_facts`

- hash: 4ab8b47172
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Deny-by-default test that op q leaves all registers and frame slots alone except its register destination.

**Needs.**  1. No hazard bits beyond read/flags/branch/return/trap/hint.
2. SWITCH ops (r12) excluded.
3. Helper-lowered FP ops excluded.
4. Destination is not an lval store.
5. Op has no hidden clobber absent from op_props.

**Checked by.**  1. 192-194. 2. 198. 3. 202. 4. 206. 5. NOTHING (depends on op_props.h accuracy; deny-by-default design).

**Tried.**  a1.c, a2.c: ordinary ALU/branch ops pass, tables reset on others; no miscompile.

**Open.**  Op_props correctness per op not audited (e.g. soft-int division via __aeabi_idiv, if marked only as ALU). Not tested with a program.

## `ra_dfs_width`

- hash: 0d75a26284
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of an access to a slot, 0 if unknown (complex, struct, other).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ra_dfs_is_slot`

- hash: 7ab385fff5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for an unnamed-symbol StackLoc operand with negative vreg.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ra_cp_use_is_redirectable`

- hash: 81d550f268
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 0 for ops whose operands are pinned to physical registers or whose dest may not alias a source.

**Needs.**  1. Every op with register-pinned or dest-no-alias operands is listed.

**Checked by.**  1. NOTHING: the list is by hand, not derived from op props.

**Tried.**  Not exercised by a1/a2. out/v1.c, v2.c, v3.c (verification, Opus: loop rotations, swaps, 64-bit and asm goto copies) ran it (6 of 6 lines over v2): same. Candidates like LONGJMP, NL_LONGJMP, BLOCK_COPY, SMLAL family not checked against op list in tccir.h.

**Open.**  Ops with early-clobber dest (UMULL/MLA are listed); op set added later is default-allowed: opposite of deny-by-default.

## `ra_cp_src_regs_clobbered`

- hash: 07bf7b3c2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 if any other non-stack interval overlapping [lo,hi] uses one of keep's registers.

**Needs.**  1. All intervals incl. fixed/precolored ones appear in ls->intervals.
2. Registers used only as scratch by the encoder (not intervals) are not the concern.
3. r1 of other intervals compared as raw value (PREG_NONE never equals a real reg).

**Checked by.**  1. loop over intervals 726-737. 2. NOTHING (live_regs_by_instruction not consulted). 3. regs[] holds real regs; keep->r0 not range-checked here but caller checks 881.

**Tried.**  Not reached by a1/a2, nor by the verification programs out/v1.c-v6.c (loop rotations, swaps, phi copies: their copies stop at line 1002, the source dies before the copy's last read). Rework (2026-12-10): out/c3.c (an __aeabi_dadd-like soft-double routine: 64-bit `a_bits`/`b_bits` copies of punned double parameters, a conditional swap, many 64-bit temporaries; plus a 64-bit loop copy) gets a candidate to line 1005 at -O1, -O2 and -Os: same, 14 of 15 lines ran, not 739 (every interval scan found an overlapping interval on the source's registers, so the copy was kept). c1.c/c2.c of the rework (inlined parameter bindings, loop-invariant phi copies, select copies) stopped earlier (912 co_member, 998 no redirectable read).

**Open.**  The `return 0` path (line 739, the copy removed) not run. Call-clobbered registers across a call in [lo,hi] (r0-r3 clobbered by a call without an interval) — not checked here; callers' reads in a call window are excluded by 'redirectable' list, but a call between copy and use is not. Not tried.

## `ra_iv_map_build`

- hash: 62b9fa95c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds an open-addressing hash map vreg to first interval index and count.

**Needs.**  1. Table size > number of intervals (always free slot).
2. vreg 0 is the empty marker: an interval with vreg 0 is unrepresentable.

**Checked by.**  1. size >= 2*n (759-760). 2. NOTHING.

**Tried.**  VREG 0 is TCCIR_VREG var 0 encoding? Encoded vreg of type VAR position 0 may be 0; not tried with a program.

**Open.**  vreg value 0 (if the encoding allows) gets idx lost: e[i].vreg stays 0 and count++ on slot 0 repeatedly; lookup then returns not found. Not examined further.

## `ra_iv_map_first`

- hash: 442d9e9516
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns index of vr's first interval, else -1.

**Needs.**  1. Same sentinel assumption as build; table not full.

**Checked by.**  1. build guarantees load <= 1/2.

**Tried.**  none

**Open.**  nothing

## `ra_iv_map_only`

- hash: fe4fe8f18c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the sole interval of vr or NULL, with its count.

**Needs.**  1. Same as map_first.

**Checked by.**  1. as above.

**Tried.**  none

**Open.**  nothing

## `ra_dfs_dead_to_return`

- hash: 7477c77385
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when the store at `at` to [off, off+w) can be deleted: a straight line of loads, stores, assigns and register computations leads to a RETURN, and nothing on it names an overlapping slot. Returns 0 otherwise.

**Needs.**
1. The walk follows every path from the store. A jump, call without a result, indirect branch or any other op with no register destination ends it with 0.
2. Nothing on the tail reads an overlapping byte of the slot: sources, destinations, the MAC accumulator, and any width that is not statically known (complex, struct, 0 width).
3. RETURNVALUE does not read the slot itself, in whole or in part.
4. Nothing can reach the slot except by naming it: no address escape, asm, setjmp, VLA or static chain (the caller must guarantee this).
5. Every slot operand is recognised: tag STACKOFF, not a symbol, vreg < 0.
6. The walk stops conservatively when RA_DFS_TAIL_LIMIT steps are used up (return 0).
7. Nothing outside the IR reads the slot after the return (epilogue, stack-protector canary, etc.).
8. Calls with a result (default branch, line 508) cannot read the slot: this needs condition 4.

**Checked by.**
1. 507-510 (default → return 0 unless has_dest && dest vreg >= 0)
2. 514-531 (all four operand slots; overlap test at 530; ow == 0 → return 0 at 528)
3. 490-495 (overlap test; rw == 0 → return 0)
4. regalloc_post.c: ra_dead_frame_store_elim, lines 563-575 (asm/setjmp/VLA/chain ops return 0), 584-586 (`Addr[slot]`, llocal, indexed/postinc return 0), 548 (static chain)
5. 449 (ra_dfs_is_slot)
6. 475 (the loop bound, then 534 return 0)
7. NOTHING (not checked in this function; the stack-protector canary was not shown to be at risk, see Tried)
8. same as 4 (caller)

**Tried.**
- 7: a1.c (-fstack-protector-strong, union + char buffer) ran 13 of 40 lines, same.
- 1, 2: b1.c, e1.c, g1.c (unions with partial-width cold-path reads, a final store followed by a return) ran 28-30 of 40 lines, same.
- 3: RETURNVALUE branch (lines 489-496) NEVER ran in any program. The pre-RA passes drop the dead stores first, and I could not build a tail that the reload-elim leaves for this function.
- b2.c, a2.c: missed (0 lines), the optimizer promoted the locals.

**Open.**  Weak: the code hardly ran. Lines 479, 483, 489-496, 509, 534 were never executed (RETURNVOID, RETURNVALUE, NOP skip, the tail limit). The RETURNVALUE slot test, the 4-operand loop with an MLA accumulator, and the RA_DFS_TAIL_LIMIT path are unchecked. The post-RA IR is not visible in the dump, so I could not see why the walk ended early. No new bug found. The two open label-address reports apply to the pass the function belongs to, not to this function (an IJUMP ends the walk).
