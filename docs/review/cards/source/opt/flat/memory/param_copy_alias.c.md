# source/opt/flat/memory/param_copy_alias.c

## `pca_try`

- hash: 1372e7e7b0
- status: draft
- report: pca-sret-copy-at-jump-target.md, pca-local-source-rename-truncates-struct-offset.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Given a word-by-word (or memmove) copy `dst = src` that fills a whole local `dst`, it renames every reference to `dst` onto
`src` (a by-value parameter's memory, a local source with no other use, or the buffer a struct-returning call filled right before)
and turns the copy into NOPs; returns 1 if it did.

**Needs.**
1. `dst` is exactly one whole frame object, the copy covers it, and overshoots it by less than a word.
2. A local source is one whole frame object the copy reads completely, does not overlap `dst`, and lies below the frame base.
3. For a parameter source: the template is not a STRUCT operand and `0 <= src`, `src + size <= 32767`.
4. For every STRUCT-typed operand renamed, the new offset (`noff`) fits the 16-bit `aux_data` it is stored in.
5. Nothing but the copy reads the parameter (any other reference to it rejects); a local source is not read or written after the copy.
6. Before the copy a local source is written only by the prologue's stores, or (call-buffer shape) only by the one struct-returning call whose
   hidden pointer is parameter 0, whose recorded result size equals the copy size.
7. `dst` is not read or written before the copy (entry-block shape); a volatile `dst` or volatile copy word keeps its copy.
8. Every reference to `dst` is a plain frame slot (not a spilled address, not vreg-backed) and every operand slot of every instruction is looked at.
9. The copy runs once, before anything can run it again (entry shape), or runs only directly after its call (call-buffer shape): no jump
   target at or inside the copy, none between the call and the copy.
10. In the call-buffer shape the address of `dst` never escapes, so the call cannot see its buffer under another name.
11. Nothing names `dst` outside the IR operands (inline asm "m" operands lowered from saved SValues, a frame reachable otherwise); no non-local
    exit (`longjmp`) leaves the call-buffer half written while `dst` is still read.
12. The renamed `dst` keeps what the objects were: alignment of `dst` (`_Alignas`), width, signedness, volatility, and lifetime scope of the source object
    (the source's block may end before `dst` is last used).
13. The renamed operand copies btype, lval, unsigned, complex, long-double and aux of the old operand.

**Checked by.**
1. param_copy_alias.c 392-394.
2. 398-401 (`ssz`, `pca_in` both ways) and 402 (`offset + size > 0`).
3. 405.
4. NOTHING for a local source (405 bounds only a parameter source; line 504 truncates `(int16_t)noff`): bug pca-local-source-rename-truncates-struct-offset.md.
5. 429-430 (parameter: any reference, local: `i > c->first`), 431-438.
6. 431-438 with `pca_is_sret_buffer_arg` 322-332 (param idx 0, `ir->sret_calls[call_id] == c->size`) and `pca_sret_copy_follows_its_call` 343-364.
7. 448 (`i < c->first && !sret_src`), 452, 454-455; volatile words of the copy: 176 in `pca_match_chain`.
8. 442-449 (`pca_is_local_slot`, `irop_is_llocal`, `irop_get_vreg(op) < 0`), 49-50 `pca_nops` (the UMAAL operand is deliberately not counted: not looked at).
9. Entry shape: 531-549 (`entry_end` at the first jump target or control transfer; instruction 0 as a target rejects) and the chain `limit` at 563.
   Call-buffer shape: NOTHING (`pca_sret_copy_follows_its_call` looks at instruction kinds only, never `is_jump_target`): bug pca-sret-copy-at-jump-target.md.
10. 465-466 (`tcc_ir_frame_range_escapes`; the analysis itself is another function, not reviewed).
11. NOTHING (top guard 526-527 lists debug, bounds, static chain, captured, nested, label address; not `inline_asm_count` as `nrvo_frame_hidden` does, not setjmp).
12. NOTHING for alignment and scope of the source object (see Tried); width/signedness/volatility: 483-492, 452, 176.
13. 483-492 (btype, is_lval, is_unsigned, is_complex, `irop_copy_ldouble`, aux).

**Tried.**
- Condition 9, call-buffer shape: `out/h1.c` (backward `goto` to the copy) and `out/h2.c` (do-while around the copy) are judged "hit": the loop runs the copy without the call and `t` is `s`.
- Condition 4: `out/i1.c`, a 40000-byte array between `t` and the source, is judged "hit": the by-value argument reads `StackLoc[25492]` for `StackLoc[-40044]`.
- Condition 12, scope of the source object: `out/a2.c`, `out/f1.c`, `out/f2.c`, `out/n1.c` (source in an inner block, `t` outside, escaped pointer read after a later block whose local could take the bytes, also in a loop, also a volatile later local): "same"; the colouring did not share the bytes in any of them, so this is attacked, not guarded.
- Condition 12, alignment: `out/m1.c`, `out/m2.c` (`_Alignas(8)` dst, 4-aligned source, address printed): "same"; the frame happened to put the source on 8 bytes.
- Condition 5, parameter read in other forms: `out/d1.c` (`&a1` taken): "missed", rejected at 430 because the PARAM vreg matches; `out/e1.c`, `out/e2.c` (static inline callee called twice with the same struct): "same". The partial-copy-of-a-larger-parameter forms (`out/b1.c`-`out/c4.c`) are lowered through a pointer, not a direct slot chain: "missed", the pass never matched them.
- Condition 11, inline asm: `out/j1.c` (parameter source, `"m"(t.a[2])`) is "hit" but `out/j3.c` (same asm, no copy at all) is "hit" too: that is known `asm-memory-operand-loses-its-address.md`, which hides this condition. `out/j2.c` (`"r"(&t)`): "same", the LEA is an IR operand.
- Condition 11, longjmp: `out/g1.c`, `out/g2.c` (setjmp around `s = f(k); t = s;`), `out/l1.c`, `out/l2.c` (callee reads a global pointer to `t`): "missed" or "same"; the front end puts a temporary and a memmove between call and copy, or the dst reference before the call rejects (449), and tcc's callee copies its result only at its end, so no half-written buffer was ever observed.
- Condition 9, `asm goto` jump back to a label before an entry-block copy (`out/k1.c`): "missed", the label ends the entry block.
- Conditions 1-3, 6-8 and the chain/memmove matching: only the positive shapes ran (`a1.c`, `a2.c`, `e1.c`, `e2.c`, `m1.c`, `m2.c`: 54-66 of 79 lines each); no program was built against 1, 2, 7 or 8 on their own, so those lines are read, not attacked. The `memmove` form (`pca_match_call`) was never reached by any program.

**Open.**
- Not reviewed: `tcc_ir_frame_range_escapes` / `nrvo_uses` (condition 10), `pca_match_chain`/`pca_match_call` only read (a jump target inside a chain is the same root as the first bug), the callers' use counts (`PcaUses`) beyond reading.
- Condition 11 (inline asm naming `dst` through a saved SValue): no program could separate it from the known asm "m" bug; `pca_try` itself does not test `inline_asm_count`. Worth a retest once that bug is fixed, with a parameter source and `"m"(t.a[2])`.
- Condition 12 (scope, alignment) not guarded in this function and never broken; the frame colouring may protect it by accident.
- `longjmp` out of the sret call was not shown to matter; it needs a callee that writes its hidden buffer early (NRVO) and a caller shape where the call and the copy are adjacent.
- 30 of the 40 allowed programs were used; 5 were "hit" (h1, h2, i1, and j1, j3 which are the known asm bug); the other 25 were "same" or "missed" and prove nothing.

## `pca_nops`

- hash: a2ed5984a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of operand-pool slots an op uses (dest/src1/src2 plus the fourth slot of SLOT3 ops, except UMAAL).

**Needs.**
1. the count equals the operands the op really stores
2. UMAAL's accumulator, left out, cannot hold a TEMP or slot a scan must see

**Checked by.**
1. irop_config has_* and IROP_A_SLOT3 (line 48-50), same formula as sra.c / slot_const_store_fold.c
2. UMAAL is made in regalloc_entry.c after every pass, so this pass never sees it

**Tried.**  p1.c (judged same): the scanning loops ran over real chains.

**Open.**  Other ops with extra pool operands not in SLOT3 not checked.

## `pca_temp_pos`

- hash: b6cbaae6cc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index into the use-count array for a plain TEMP vreg in range, else -1.

**Needs.**
1. only TEMPs with no flag bits map to a count
2. index below u->size

**Checked by.**
1. lines 91, 94
2. line 94

**Tried.**  none needed.

**Open.**  nothing

## `pca_uses_adjust`

- hash: 404bcfd46c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds delta to the use count of the operand's TEMP, if counts are built.

**Needs.**
1. counts stay equal to the operand occurrences after each edit

**Checked by.**
1. callers in pca_try adjust -1 for every old operand and +1 for every new one (lines 519-520, 543)

**Tried.**  p1.c ran it.

**Open.**  vregs encoded with flags are skipped by pca_temp_pos and then counted by the slow scan: consistent.

## `pca_uses_build`

- hash: 1a03ac0b88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds per-TEMP operand counts over all non-NOP instructions.

**Needs.**
1. same operands scanned as pca_nops
2. size covers every TEMP position

**Checked by.**
1. pca_nops
2. first pass takes the max (lines 109-122)

**Tried.**  p1.c ran it.

**Open.**  nothing

## `pca_temp_uses`

- hash: eded1717d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of operand occurrences of vreg vr in the function.

**Needs.**
1. counts exact at the call, after earlier rewrites
2. vregs outside the table are counted by scan

**Checked by.**
1. pca_try keeps counts in step
2. lines 142-151

**Tried.**  p1.c ran the table path; scan path (142-152) not reached.

**Open.**  scan path unreached; it is a plain loop.

## `pca_match_chain`

- hash: b2d5734530
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Matches consecutive LOAD T<-S+4k; STORE L+4k<-T word pairs and fills the PcaCopy.

**Needs.**
1. each pair adjacent, word-sized, non-volatile
2. T used exactly twice
3. offsets contiguous, same source identity
4. destination a plain local slot
5. safety of the rewrite itself is pca_try's job

**Checked by.**
1. lines 163-177
2. line 191
3. lines 188-190
4. line 173
5. pca_try

**Tried.**  p1.c f (struct param copied to local, address of the local escaped, stores through it): same.

**Open.**  Jump targets between pairs in the non-entry range not probed; rewrite only allowed there for sret source.

## `pca_addr_temp`

- hash: 45608fadc4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when instruction k defines tv as the address of a local, non-lval, non-llocal slot.

**Needs.**
1. defining op writes tv
2. source is an address, not a load

**Checked by.**
1. lines 211, 214

**Tried.**  (Opus verification, 2026-12-08) p4.c (96-byte struct param copied into a local by struct assignment in f, by memmove in h): same; 7 of 9 lines ran, not 212, 215.

**Open.**  vreg of the slot operand is not tested here; pca_try's local-source path copes by vreg identity. Not probed.

## `pca_next`

- hash: b58c260255
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Next non-NOP index in [j, limit) or -1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `pca_word_btype`

- hash: b59a11ceb9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-complex INT32 operand.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `pca_is_local_slot`

- hash: 800b93bb7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a vreg-less, non-param local STACKOFF operand; returns its offset.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `pca_is_copy_fn`

- hash: 3e86e9b45a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the callee is a library memcpy/memmove helper by name (user functions of that name excluded by ir_opt_helper_table_name).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  (Opus verification, 2026-12-08) p4.c (memmove call in h): same; 5 of 6 lines ran.

**Open.**  nothing

## `pca_in`

- hash: 95a6425adb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when off lies in [base, base+size).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  (Opus verification, 2026-12-08) p4.c: same; both lines ran.

**Open.**  nothing

## `pca_match_call`

- hash: f85a39c88f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Matches Ta<-&L; Tb<-&S; PARAM0..2; CALL memcpy/memmove with constant size and fills the PcaCopy.

**Needs.**
1. six consecutive non-NOP instructions of this shape, one call id
2. address temps used exactly twice
3. size positive, multiple of 4
4. destination a local slot
5. size vs object sizes checked by pca_try

**Checked by.**
1. lines 237-254
2. line 263
3. line 269
4. line 266
5. pca_try lines 395-407

**Tried.**  p1.c/p3.c: path not reached past line 244 (small copies are expanded to words; the 96-byte struct is not passed in this shape). No program of Sonnet's tested lines 245-281. (Opus verification, 2026-12-08) p4.c (96-byte struct param copied into a local by assignment in f, memmove in h): same; 37 of 44 lines ran, not 253, 258, 261-264, 267, 270.

**Open.**  Whole match_call acceptance path is untested by me; source slot with a vreg not probed.

## `pca_is_src_ref`

- hash: a9c61fbf2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when op names the copy's source: its template vreg or a slot in the source range.

**Needs.**
1. any reference to the source range, same address space (param vs local), is seen

**Checked by.**
1. lines 295-301 (param flag equal, vreg-less local unless template vreg)

**Tried.**  p1.c did not run it (judge: not run). (Opus verification, 2026-12-08) p4.c: same; 8 of 11 lines ran, not 293, 296, 300.

**Open.**  Operands reaching the source through a pointer are not names; pca_try rejects param/source references after the copy, and an address-taking LEA is an operand in range.

## `pca_is_copy_ins`

- hash: cff1f62c6a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when index i is one of the instructions the matched copy consists of.

**Needs.**
1. exact membership

**Checked by.**
1. lines 306-310

**Tried.**  p1.c did not run it (judge: not run). (Opus verification, 2026-12-08) p4.c: same; 6 of 7 lines ran, not 311.

**Open.**  nothing

## `pca_is_sret_buffer_arg`

- hash: bcc392702a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when operand k of q is the by-address hidden sret pointer (param 0 of a recorded sret call) naming the copy's source slot, with the call's recorded size equal to the copy size.

**Needs.**
1. q is a FUNCPARAMVAL, k==0, operand is an address (not lval, not llocal).
2. Its offset is exactly c->src.
3. Param index is 0 and call_id is in range of sret_calls.
4. The call's recorded sret size equals c->size (so the call fills exactly the bytes the copy reads).

**Checked by.**  1: line 322. 2: line 324. 3: lines 327-331. 4: line 332.

**Tried.**  Nothing with NOTHING.

**Open.**  Whether sret_calls is ever stale after inlining or call duplication was not looked at. Op is not checked to be a local (frame) operand beyond the offset match; callers test pca_is_src_ref first.

## `pca_sret_copy_follows_its_call`

- hash: 3522e24283
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when, between the hidden-pointer argument and the copy, there are only that call's own param/call instructions (at least one call), and no jump target lies from the instruction after the pointer through the copy's last instruction.

**Needs.**
1. No label/jump target inside (arg_idx, last], so the copy never runs without the call right before it.
2. Between arg and copy only NOPs and instructions of the same call id; the call itself is among them.
3. Hence source and destination are equal at every point after the copy.

**Checked by.**  1: lines 356-358. 2: lines 359-373 (any other op returns 0; saw_call at 374). 3: follows from 1+2 plus pca_try's rule that no other source reference follows the copy (pca_try 440) and no other store to the destination (465).

**Tried.**  Programs out/p1-p3, p5-p7 (loops, copy re-entered by goto, second call refilling the source, source/dest written after the copy): all agree at every level. A read of the destination between call and copy is impossible to place, since any LOAD there makes line 372 return 0.

**Open.**  A label exactly at arg_idx is allowed on the argument that the call re-runs; not exercised with a branch into the middle of argument evaluation of an earlier, different call.

## `pca_may_follow_sret_call`

- hash: 673f07c270
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Cheap pre-filter: walks back from the copy over NOP/PARAMVOID/CALL ops and returns 1 when some FUNCPARAMVAL on the way is the sret hidden pointer to the copy's source and the copy follows its call.

**Needs.**
1. Rejects parameter sources (sret buffers are locals).
2. Stops at the first op that is not call-related.
3. Agrees with the verdict pca_try later reaches in its full scan.

**Checked by.**  1: line 383. 2: line 392. 3: same predicates as pca_try 444 (is_src_ref, is_sret_buffer_arg, follows_its_call); pca_try still redoes the full scan.

**Tried.**  p1-p3, p5-p7 reached it; no difference.

**Open.**  It does not stop at a FUNCPARAMVAL of an unrelated earlier call (keeps walking back); safe because the final check is call-id based.

## `tcc_ir_opt_param_copy_alias`

- hash: 42ad14e6ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass driver: finds copies (word chain or memmove call) of a parameter, local or sret buffer into a local and, via pca_try, renames the destination onto the source and NOPs the copy.

**Needs.**
1. Pass disabled for debug, bounds checking, static chain, captures, nested functions, label addresses.
2. The entry-block bound is right: first jump target or control transfer; entry_only copies must lie inside it.
3. Instruction 0 is not a jump target.
4. After a rewrite, scanning resumes after the copy's last instruction and counters stay consistent.

**Checked by.**  1: lines 537-538. 2: lines 542-559 and limit at 574. 3: line 560. 4: lines 585 and uses_adjust in pca_try.

**Tried.**  Seven programs in out/, p1-p7 (sret loops, goto loops, conditional copies, odd sizes 10/13, write to source or destination after the copy, address-of destination in a loop): no level differs. Known open report pca-local-source-rename-truncates-struct-offset.md is for a different path (not hit, not reproduced).

**Open.**  Only the sret path was attacked in depth. SETJMP/returns-twice is only handled via the entry-block cut for entry_only copies; for the non-entry sret shape a setjmp return between call and copy is excluded by the follows_its_call op check.
