# source/opt/flat/memory/param_copy_alias.c

## `pca_try`

- hash: 1372e7e7b0
- status: draft
- report: pca-local-source-rename-truncates-struct-offset.md, pca-overaligned-local-renamed-onto-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: rewrites

**Says.**  Renames every reference to a local struct copy `dst` onto its source (a by-value parameter, a local, or a call's sret buffer) and NOPs the copy, when the source is not touched and the destination is only used after the copy.

**Needs.**
1. dst and src are whole frame objects of the copy's size, not overlapping.
2. The source is not written, nor its address taken, anywhere except the entry prologue stores or the sret call that fills it (and a param source is never touched at all).
3. The destination is only referenced after the copy (or the call buffer shape), by plain slots, not volatile, and not stored to when the source is the call's buffer.
4. The sret call is immediately before the copy, with no jump target between, and dst's address does not escape.
5. The renamed offset fits the operand: STRUCT operands keep it in int16.
6. Every operand type of the pool is visited: operand count (pca_nops) covers every op's slots.
7. The destination's alignment is not larger than the source's: the object lives at the source's address afterwards.
8. Address of the renamed object, if taken, means the same thing (identity, ordering of `&dst` vs `&src` unobservable).

**Checked by.**
1. 404, 409-412 (sizes, overlap); 
2. 433-450 (any reference to the source other than the allowed ones returns 0), 440 for params, 476 for escapes of sret case; asm/address-taken writes: reference scan at 433 sees the operand of `&src` too.
3. 459-466; 463 volatile.
4. 419 + pca_sret_copy_follows_its_call (356-358, 359-373), 476.
5. line 416 bounds a parameter source; local source: NOTHING (open report pca-local-source-rename-truncates-struct-offset.md).
6. 428 pca_nops (not exercised for exotic ops).
7. NOTHING.
8. NOTHING (only the identity of dst vs src; not independently probed).

**Tried.**
5. Open report covers it; not reproduced again.
7. out/align.c: `_Alignas(8) struct S l = p;` with p a stack parameter: -O1/-O2/-Os give address & 7 == 4, hosts 0: new bug, pca-overaligned-local-renamed-onto-param.md. out/s3.c: `f` (aligned(16) copy of a param) is wrong at -O0 itself (o0, known overaligned-local-slot-not-aligned.md); `g` (a local source `t` copied into `_Alignas(8) l`) prints 0 everywhere: the local-source branch was not taken, so the local-source half of item 7 is unproven.
8. out/escape.c, out/end.c (address of local used as loop end, `(&l + 1) - &l`, pointer stored in a global then call): same, but only 55-58 of 79 lines ran; the escape lines did not.
2. out/slot.c, rec.c (recursive param rotation), out/s1.c, s2.c, r1.c, r2.c (sret copy into second local in branches, loops, goto into the middle, volatile read, escape through a global, source re-called after the copy): same. r1.c reached the sret path (444-448, 476); 449, 460, 464-466, 472 never ran.
out/asm.c, asmp.c: hits, but asmp.c has no copy at all (the pass changes nothing); that is the open asm-memory-operand-read-forwarded-to-a-value.md (deref_indexed fusion turns the "m" marker `&P4 + 4` deref into a LOAD_INDEXED value), not this function. out/asmm.c and out/lj.c: missed (0 lines).

**Open.**  Weak: the local-source branch (413-415, 417), the volatile-destination (460, 464) and the sret-store lines (465-466) were never reached; out/lj.c (setjmp/longjmp around an sret copy) was "missed" (0 lines). Callers' matching (pca_match_chain, pca_match_call) were not reviewed. The first-operand-of-asm and tail-call cases were not tried beyond escape.c.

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
