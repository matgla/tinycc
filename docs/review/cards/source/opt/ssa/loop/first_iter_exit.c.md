# source/opt/ssa/loop/first_iter_exit.c

## `ld_step`

- hash: f29265c2da
- status: draft
- report: fie-narrow-store-through-pointer-replaces-whole-local.md, fie-lea-into-untracked-temp-not-marked-address-taken.md, fie-call-ignores-static-chain-write.md, lcs-preloop-store-to-var-keeps-old-constant.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Updates the known constant / `&V` value of each VAR and TEMP for one instruction on the straight-line path from function entry to the header's exit branch; returns 0 on control flow.

**Needs.**
1. Control flow on the walked path ends the walk.
2. No hidden entry into the walked region.
3. Every redefinition of a tracked vreg updates or clears its state.
4. A store sets V to the stored value only if it covers all of V.
5. A load or copy yields V's value only at the same width and signedness (truncation, extension).
6. Every local whose address escapes is marked address-taken.
7. A call clears every local the callee can write, including through the static chain.
8. A store through an unknown pointer clears every local it can reach.
9. Writes without a plain dest (STORE_INDEXED, STORE_POSTINC, BLOCK_COPY, asm, ASSIGN through a VAR pointer) clobber memory.
10. Volatile locals are not treated as constants (the CMP must not be dropped).
11. A setjmp second return does not reach the walked state.

**Checked by.**
1. 122-128. TRAP is not listed (harmless: nothing after it runs).
2. first_iter_exit.c: fie_try_candidate (entry pred starts at instruction 0), not ld_step.
3. 150, 167-169, 189-192, 206-209, 266. A STORE with a non-lval VREG dest reaches 248 and does not clear the dest: NOTHING.
4. NOTHING (report: narrow store).
5. NOTHING.
6. 166, but skipped by 160/163 (report: untracked temp). `&V` resolved at 86 never marks V: NOTHING.
7. 144 covers only LEA-marked locals (report: static chain).
8. 248, 182, 261, only for marked locals (see 6).
9. STORE_INDEXED / STORE_POSTINC with non-lval dest take 262-266 and do not clobber memory: NOTHING. ASSIGN with an lval VAR-pointer dest (181 tests TEMP only): NOTHING. BLOCK_COPY: 257-261 only if its dest is lval: NOTHING.
10. NOTHING.
11. 137-144; a second return needs a longjmp, which comes from a call after the walked setjmp (by reading).

**Tried.**
- 3 (non-lval STORE): `out/h.c` (inlined memset) hit, but in ssa:loop_const_sim (lcs-init-state-skips-register-local-store.md); ld_step's own path not shown.
- 5: `out/e.c`, `out/e2.c`, byte read of an int, same (earlier passes folded or reshaped it).
- 6 (`&V` without LEA): `out/b.c` same; the front end emitted LEA.
- 9: `out/d.c` indexed store through a pointer copy, same; `out/i.c` double pointer, same (its hit is the memset function).
- 10: not run; a dropped volatile read is invisible to the judge.

**Open.**  Conditions 5, 9 and 10 are attacked weakly or not at all. Lines 146-150 (call or setjmp dest) and 182-183 never ran. `ld_eval_branch` (width and signedness of compared constants) was not reviewed.

## `fie_try_candidate`

- hash: 403445fd06
- status: draft
- report: fie-exit-test-not-the-one-the-branch-reads.md, fie-setjmp-reentry-loses-loop.md, fie-call-ignores-static-chain-write.md, fie-lea-into-untracked-temp-not-marked-address-taken.md, fie-narrow-store-through-pointer-replaces-whole-local.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  If the walk from instruction 0 proves the header's exit branch taken on first entry, it makes that `JUMPIF` a
`JUMP`, NOPs the compare and the rest of the loop, and returns 1.

**Needs.**
1. The header is entered from outside only by fall-through from the walked code.
2. No other loop block is entered from outside the loop.
3. Computed gotos and other hidden label entries do not reach the loop.
4. No returns-twice call lets execution resume before the header with other values.
5. The walked instructions 0..jumpif are one straight path.
6. `test_idx` is the instruction whose flags the `JUMPIF` reads.
7. No other instruction (kept header code, exit path) reads the flags of the deleted compare.
8. The tested operands do not change between the compare and the `JUMPIF` (the state is taken at `jumpif_idx`).
9. The walk's values are right: calls, stores, address-taken locals, widths, volatile.
10. The `JUMPIF` target is outside the loop.
11. Header code before the `JUMPIF` is kept.

**Checked by.**
1. 384-388
2. 390-398
3. loop_cand.c: fie_collect_cands (`tcc_ir_cfg_loop_has_label_block`)
4. NOTHING (report: setjmp)
5. 317-321 with 122-128
6. NOTHING (report: exit test)
7. NOTHING (report: exit test)
8. NOTHING (holds if 6 is fixed by requiring adjacency)
9. `ld_step`, partly: the three older reports; volatile is NOTHING (setjmp report)
10. 416-419
11. 444

**Tried.**
- 4: out/a.c, h.c (setjmp before the loop, longjmp back with a changed volatile local): hit, report fie-setjmp-reentry-loses-loop.md.
- 6, 7: out/e.c, f.c (float compare between the loop's `CMP` and its `JUMPIF`, soft and hard float ABI): hit, report fie-exit-test-not-the-one-the-branch-reads.md.
- 7, exit path reading the compare's flags: no program built for it.
- 8: `i++ != 0` and `j-- == 5` loop tests (d.c): same.
- 9, `&x` passed to a call, stored in a global or a struct, or chosen by `?:` (c.c, i.c): same, but the pass did not fire.
- 9, narrowing and union or 64-bit punning (g.c): same, the pass did not fire.

**Open.**  Asm goto as the entry block's terminator, and `__builtin_setjmp`, were not run. 7 on the exit path is
unattacked. `ld_step` was not reviewed beyond what the programs above touch.

## `ld_clear_all_addrtaken`

- hash: a81ebde7cf
- status: draft
- report: fie-lea-into-untracked-temp-not-marked-address-taken.md, fie-call-ignores-static-chain-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forgets the tracked value of every local whose bit is set in var_addrtaken (called at calls, unmodelled stores, stores through unknown pointers).

**Needs.**
1. Every local that may be written by the clobbering instruction has its var_addrtaken bit set.
2. The bit set covers all vars the walk can track (v < LD_MAX_VARS, same bound as var_state).

**Checked by.**
1. Only ld_step's LEA case (line 166) sets a bit, and only when the LEA dest is a tracked temp: temp >= LD_MAX_TMPS skips it (open report fie-lea-into-untracked-temp...). Locals captured by nested functions are never marked (open report fie-call-ignores-static-chain-write). A bare `&V` STACKOFF operand copied by ASSIGN (ld_resolve line 86) would not mark either; no program reached that form (the frontend emits LEA).
2. Loop bound and array size are the same constant.

**Tried.**  a1.c (call setz(&x) before a loop, x != k): IR has `T0 <-- &V0` LEA, bit set; judged same. a2.c (p[k]=0, *(volatile*)(p+k)=0 through &x): store via a computed temp clears; same. a3.c (`p->a = v` / `*p++ = v` through &x, then `while (x != 5)`): judged hit at -O2/-Os (f gives 0, hosts 2), not this pass: `TCC_DISABLE_PASS=ssa:loop_const_sim` fixes it, first_iter_exit off does not; IR `V0 <-- #5 [ASSIGN]; V0 <-- T1 [STORE]` is the known lcs-preloop-store-to-var-keeps-old-constant.md (verification). a6.c (verification): five loops whose entry value is stored through &i or an array slot; the pass fires, judged same.

**Open.**  Whether an ASSIGN of a VAR-vreg STACKOFF non-lval operand or STORE_INDEXED/STORE_POSTINC (default case, non-lval dest, so no clear) can reach the walk before the pass; I never saw those forms in the IR at this point.

## `ld_decode_vreg`

- hash: c1ce3399a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes a VAR or TEMP vreg of the operand into kind and position; 0 for anything else.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ld_slot`

- hash: 7a39ad73a1
- status: draft
- report: fie-lea-into-untracked-temp-not-marked-address-taken.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the state slot of a VAR/TEMP below the table bounds, else NULL.

**Needs.**  none beyond the types (callers must treat NULL as unknown and, for a LEA, still mark the address-taken bit; that is the open report)

**Checked by.**  n/a

**Tried.**  none

**Open.**  nothing

## `ld_resolve`

- hash: 1b076848f0
- status: draft
- report: fie-narrow-store-through-pointer-replaces-whole-local.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives the tracked constant or LEA of an operand, or 0 when unknown; follows one level of load through a known &V.

**Needs.**
1. An immediate operand is its value in the type of the consumer.
2. A STACKOFF lval read is the whole value of V (offset and width ignored).
3. A tracked slot is current (all writes since were seen by ld_step).
4. A value held for a narrower destination was already narrowed.

**Checked by.**
1. irop_get_imm64_ex; earlier passes fold constants.
2. NOTHING in this function: offset and operand width are not looked at; stores of narrower width through &V are the open report. Direct STACKOFF accesses with VAR vreg and offset != 0 were not constructed.
3. ld_step plus ld_clear_all_addrtaken (see there).
4. Frontend/const passes normalise imm before this pass: a5.c (unsigned char c = 0x105, loop-carried) showed UBFX #256 / normalised #5.

**Tried.**  a5.c judged same (narrowing is applied by the frontend: V1 <-- #5). a4.c IR only: 64-bit to int truncation of a constant was folded by earlier passes before first_iter_exit.

**Open.**  A narrowing ASSIGN of a constant that earlier passes do not fold; STACKOFF offset.

## `ld_eval_branch`

- hash: 31d1b79e16
- status: draft
- report: fie-exit-test-not-the-one-the-branch-reads.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Evaluates the JUMPIF condition from the TEST_ZERO/CMP at test_idx on the tracked constants: 1 taken, 0 not, -1 unknown.

**Needs.**
1. test_idx is the compare whose flags this JUMPIF reads (integer, not float).
2. Both operands resolved to LD_CONST in the compare's type; signedness comes from tok.
3. tok is an integer condition token known to evaluate_compare_condition.

**Checked by.**
1. NOTHING here: test_idx is picked by fie_try_candidate; open report fie-exit-test-not-the-one-the-branch-reads.
2. ld_resolve; compare in int64 with unsigned tokens cast to uint64: for sign/zero-extension mismatched 32-bit consts this could differ; consts are normalised in practice.
3. evaluate_compare_condition returns -1 otherwise (line 307).

**Tried.**  Only the known report's form considered; a5.c ran lines 303-305 with the right result.

**Open.**  32-bit unsigned compare of a zero-extended and a sign-extended constant.

## `ld_walk_linear_to`

- hash: b2dc610514
- status: draft
- report: fie-setjmp-reentry-loses-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs ld_step over instructions 0..stop_at-1; 0 if any is a branch, return or switch.

**Needs.**
1. The code 0..stop_at is the only way to reach stop_at on first entry (no hidden entry, no jump from outside).
2. Each instruction's effects are modelled by ld_step.

**Checked by.**
1. Caller fie_try_candidate requires header preds {block starting at 0, latch}; any JUMP/JUMPIF/IJUMP/SWITCH_TABLE in the prefix makes ld_step return 0. A returns-twice re-entry is not checked (open report fie-setjmp-reentry-loses-loop).
2. See ld_step (not in this group).

**Tried.**  a1-a5 all walked straight-line prefixes; no new failure.

**Open.**  ASM goto prefix: INLINE_ASM clears addrtaken but is not a bail.

## `ld_first_iter_prove`

- hash: 957fd74e86
- status: draft
- report: fie-exit-test-not-the-one-the-branch-reads.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 only if the linear walk succeeds and the exit branch evaluates as taken.

**Needs.**
1. Indices are valid and test precedes jumpif.
2. State is zeroed (everything unknown) at function entry.
3. The walk's facts hold at the first execution of the header test.

**Checked by.**
1. Line 328-329.
2. memset line 334; parameters are PARAM vregs and never tracked, so unknown.
3. See ld_walk_linear_to.

**Tried.**  a1-a5.

**Open.**  nothing beyond the callee notes.

## `ld_nop_fallthrough_jumps`

- hash: 6632d36fdd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns into NOP every unconditional JUMP whose target is the next non-NOP instruction.

**Needs.**
1. The jump's target index equals the first live instruction after it, so removal falls through to the same place.
2. No other instruction depends on the jump being present (labels/asm goto/table entries refer to the index, not to the JUMP).

**Checked by.**
1. Line 363 compares target with next_live (a target on a NOP stays and is merely redundant).
2. NOTHING needed: removing a JUMP does not change indices; a branch to the JUMP's own index still lands on the next live instruction.

**Tried.**  Not reached by Sonnet's programs. a6.c (verification: `*p = 10; while (i < 10) {...}` and similar, the exit proven through the store to &i) fires the elimination; all 14 lines ran, judged same.

**Open.**  A rewrite that leaves a JUMP-to-next inside a flag-sensitive CMP/JUMPIF pair was not considered (JUMP is unconditional and flags are not read after it unless the target block relies on them, same either way).

## `ssa_opt_first_iter_exit`

- hash: 9b2de2eedc
- status: draft
- report: fie-setjmp-reentry-loses-loop.md, fie-call-ignores-static-chain-write.md, fie-exit-test-not-the-one-the-branch-reads.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Repeats (up to MAX_PASSES): build CFG, try back-edge candidates smallest first, stop after the first elimination, then clean fall-through jumps; returns the number of eliminations.

**Needs.**
1. Rebuild CFG after each rewrite (done: loop re-enters at line 461).
2. Candidates are natural loops without label blocks; fire only if proven.
3. The CFG pointers (cands, member) are freed on all paths.

**Checked by.**
1. Line 461 inside the pass loop.
2. fie_collect_cands (loop_cand.c) plus fie_try_candidate; hidden entries are the open reports.
3. Lines 463, 479-482.

**Tried.**  a1-a5 (23 of 27 lines ran; not 455, 463, 486-487 since nothing fired); a6.c (verification) fires it: 26 of 27 lines, judged same.

**Open.**  Only a6.c's straight-line store forms fired; the hidden-entry reports stay open.
