# source/backend/arch/x86_64/x86_64-sum-idiom.c

## `si_walk`

- hash: c7d6beff08
- status: draft
- report: sum-idiom-dowhile-drops-first-trip.md
- by: GLM-5.4 (low), 2026-12-04
- kind: fact

**Says.**  Returns 1 only when the instructions [lo, hi] are exactly, in a straight line: the element load at `base + i * size`
(through `(long)i`, a temp address, or LOAD_INDEXED), one accumulation `acc = acc + element`, and one increment `i = i + 1`,
with element size and signedness, base and acc handed back; otherwise 0.

**Needs.**
1. The body is one straight line: no label inside (lo, hi], on a live instruction or on a NOP.
2. The body is entered only at `lo` and only when `i < bound` holds (bottom-tested shape: an entry guard in front of the header).
3. `i` changes in the body only by the one `i = i + 1`, and no other instruction defines or narrows it.
4. Every read of `i` in the body (index, address) is the pre-increment value.
5. Exactly one accumulation into `acc`: a plain 32-bit int variable, not `i`, not address-taken, not volatile; acc read once, written once.
6. The element is 1, 2 or 4 bytes, the address scale is log2(size), and the signedness handed back is the one of the load the program does; element loads are not volatile.
7. `base` is not written in [lo, hi], not address-taken, not volatile; there is exactly one base.
8. The temps the body defines are not read or defined anywhere outside [lo, hi].
9. The extension idioms accepted (shl 32 / sar 32, shl 1..2, shl 32-8n / sar|shr) keep the value they are taken for.
10. The loop ends with `i == bound` and the sum of `base[i..bound-1]`: signed `<` on 32-bit `i` and `bound` (the helper compares signed).

**Checked by.**
1. 195 for live instructions; NOPs are skipped at 193 before that test: NOTHING for a NOP that is a jump target; entry at `lo` itself: NOTHING (2).
2. NOTHING in si_walk; the caller (`tcc_ir_opt_x86_sum_idiom`, lines 438-446) has no test either. Report.
3. 207 (`dv == iv` rejected in LOAD/ASSIGN/ZEXT), 311-312 (one increment, immediate 1, source `i` or a copy of it), every other op 352-353; not address-taken / volatile: caller line 464 through `si_plain_int_var` 115-123. Width of the copies of `i`: 217-221 sets IV/IV64 from `d.btype` but does not reject a narrower `d.btype`: NOTHING (narrowing in the IR seen is UBFX/SBFX, 275-277).
4. 211 (`!incremented` on a read of the variable), 217-221 and 311 (a temp only ever gets IV from `i` before the increment or from such a temp), 244 (SCALED from IVSX only), 262 (IVSX from IVSHL32 only).
5. 319-320 (`!accumulated`, VAR, `dv != iv`, `si_plain_int_var`), 325-330 (one operand is acc, the other the value), 342 (`d.btype` INT32), 356 (`accumulated` required); any second write to acc is a LOAD/ASSIGN with a VAR dest, refused by `si_set` (79) at 213/219.
6. Size and scale: 227-228 (LOAD path), 282-283 (LOAD_INDEXED); signedness: 230 (`!s1.is_unsigned`), 287 (`!d.is_unsigned`), 270 and 335-338 (shift types). Volatile element load: NOTHING (`irop_access_is_volatile` / `tcc_ir_instr_access_is_volatile` are not called).
7. 284 and 302 (`si_invariant` 127-161: addrtaken and volatile 147-149, no definition in [lo, hi] 151-159); one base: 284, 302 (`st.have_base`), 356.
8. 359-378 (every operand slot of every instruction outside, dest, src1, src2, scale).
9. 238 (`<< 32` on an int64 dest, from IV or IV64), 244-246 (1 or 2), 250-251 and 268 (same amount back, SAR gives signed). The 250-256 / 268-272 / 332-339 paths were not run: on x86_64 the loads extend themselves and `tcc_ir_barrel_shift_at` gave no shifted operand (see Open).
10. Caller 442 and 453 (`TOK_LT`), 464-465 (`i` plain int, `bound` int32 or not a vreg); helper: `0 when i >= bound`, signed (lib/x86_64_vsum.S).

**Tried.**  The judge's compiler is armv8m-tcc, which does not contain si_walk (the file is under `TCC_TARGET_X86_64`): every judge verdict is "same, 0 of 0 lines ran". The programs below were run on x86_64-tcc (-ccompat -w -O0, -O2, -B.) against gcc -O2 and clang; "rewritten" counts the helper calls the pass inserts in the IR dump.
- Judged (all "same", 0 of 0 lines): a1_basic.c, a2_goto_lo.c, b3_types.c, d1_dowhile_min.c.
- Need 2: c1_dowhile.c, c2_dowhile2.c, c3_dowhile3.c, d1_dowhile_min.c -- a do-while enters with i >= n: rewritten, x86_64-tcc -O2 prints 9 where gcc, clang and tcc -O0/-O1/-Os print 631. Report.
- Need 1: a2_goto_lo.c (label at the body start, goto from outside), a3_label_mid.c (label in the middle), e2_label_tail.c (label after the increment, goto from outside): rotation leaves another shape, nothing rewritten, results right.
- Need 3, 4: b1_preinc.c (`a[++i]` in a for, in an empty for, `++i` before the sum, copy of i before the increment), b4_narrow.c (index `(unsigned char)i`, `(short)i`, `i & 255`): nothing rewritten, results right.
- Need 5, 6, 7: a1_basic.c, b3_types.c (short, unsigned short, signed char, unsigned char, unsigned, _Bool arrays; pointer base; negative start index; unsigned acc; 8 of 10 rewritten, the global acc stays a loop), e1_shapes.c (all 10 rewritten) (2D row, struct member, packed member, local array, pointer variable base through the plain LOAD path, `*(p + (unsigned long)i)`): rewritten, results right. a4_volatile.c (volatile int array): rewritten -- the access becomes the helper's 16-byte reads; result right for ordinary memory, not judged.
- Need 10: b2_unsigned.c (unsigned counter and bound, `<U`): nothing rewritten, results right.

**Open.**
- One bug found, on x86_64-tcc only; no judge "hit" is possible for this function with the judge given (ARM compiler). The report rests on x86_64-tcc's own output.
- Element loads through volatile memory are rewritten (Need 6); with memory-mapped I/O the helper's wider reads are a different access pattern. No program can show that in the judge.
- The extension-shift paths (lines 250-256, 268-272) and the shifted-operand path (332-339) did not run on x86_64; they were read, not executed.
- Width of a copy of `i` (line 217-221) relies on the front end never emitting a narrowing ASSIGN; not broken.
- 2026-12-04 (Claude Opus 5.5): d1_dowhile_min.c checked on x86_64-tcc: 9 at -O2, 631 at -O1 and with ssa:sum_idiom and ssa:vectorize off; report sum-idiom-dowhile-drops-first-trip.md.

## `tcc_ir_opt_x86_sum_idiom`

- hash: efb7eac1c6
- status: draft
- report: sum-idiom-dowhile-drops-first-trip.md, sum-idiom-jump-into-loop-test-skips-loop.md, sum-idiom-jump-into-body-drops-trip.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces a counted loop summing char/short/int elements with `acc += __tcc_sum_T(base, i, bound); i = bound` written over the loop's slots (x86_64, -O2).

**Needs.**
1. No hidden entry (label address, asm goto, asm).
2. Bottom-tested shape: every entry has already established i < bound.
3. Bottom-tested shape: nothing outside jumps to the CMP, the back branch or the NOPs between.
4. Top-tested shape: the body is entered only through the exit test.
5. No jump into the middle of the body.
6. The test is signed `i < bound`; i is a plain int variable.
7. base and bound are not changed in the loop.
8. The body is only load, accumulate, increment by 1: no store, call or other effect.
9. The index is i itself sign-extended (not narrowed), read before the increment.
10. Element width and signedness match the helper; acc is a plain int.
11. The body's temps are not used outside it.
12. Elements are not volatile.
13. The new code fits in the loop's slots, and an exit jump is kept for the top-tested shape.
14. The inserted call does not break values live across the loop.

**Checked by.**
1. 425
2. NOTHING (sum-idiom-dowhile-drops-first-trip.md)
3. NOTHING (sum-idiom-jump-into-loop-test-skips-loop.md)
4. NOTHING (sum-idiom-jump-into-body-drops-trip.md; si_walk 195 exempts the first slot)
5. si_walk 195 (NOP slots are skipped at 193 before the test)
6. 442, 453, 464 (si_plain_int_var)
7. 464, si_walk 254, 272, 302
8. si_walk 202-354
9. si_walk 207, 211, 238-264, 283, 311
10. si_walk 227-230, 250-251, 268-270, 282-287, 336-342; 56, 320
11. si_walk 359-378
12. NOTHING
13. 473-475, 500
14. 495 emits a real FUNCCALLVAL, so the allocator treats it as a call (later passes, not checked here)

**Tried.**
- 2/3/4: out/while_body.c (goto into the first body slot) hit -O2 -> sum-idiom-jump-into-body-drops-trip.md; out/goto_guard.c (guarded, goto to the test) hit -O2 and out/goto_test.c (unguarded `goto test`) hit -O2 -> sum-idiom-jump-into-loop-test-skips-loop.md (goto_test.c also falls under docs/bugs sum-idiom-dowhile-drops-first-trip.md). out/goto_body.c, out/goto_mid.c, out/top_body.c: same (not rewritten).
- 5: a label on a NOP slot inside the body: no program made.
- 9: a[(unsigned char)i], a[(signed char)i + 200], `unsigned char c = i`: same, not rewritten (out/narrow_idx.c).
- 10: signed/unsigned char, short, int, _Bool, casts, empty and negative ranges: same (out/types.c).
- 12: `volatile int *p` loop compiles to a call of __tcc_sum_i32 (out/vol.c, symbol seen with nm). The helper reads with 16-byte movdqu, so volatile accesses are merged; printed output cannot show it, hence no hit and no report.
- 14: doubles/float live across, VLA base, three loops in a row: same (out/live.c).

**Open.**  Volatile elements (12) look wrong but are unjudged. Nested functions sharing i/acc not tried (the hosts reject them). A jump to the back JMP of the top-tested shape not tried. The helpers' assembly was read, not stress-tested beyond out/types.c.

## `si_find`

- hash: 254dd3b276
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup of the symbol for vreg `vr` in the walk table; NULL if absent.

**Needs.**  none beyond the types (n <= SI_MAX keeps the loop in bounds; si_set guards it).

**Checked by.**  nothing beyond the types.

**Tried.**  nothing needed.

**Open.**  Nothing.

## `si_set`

- hash: 5f41431d9a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a (vr, kind, a, b) symbol for a TEMP vreg, 0 if vr is not a TEMP, already known, or the table is full.

**Needs.**  1. vr is a TEMP (each temp has one symbol; a redefinition fails the walk).
2. n < SI_MAX.

**Checked by.**  1. line 79 (vr<0, type != TEMP).
2. line 79 (st->n == SI_MAX, checked after si_find).

**Tried.**  Callers turn 0 into SI_FAIL; t2/t3 ran every line.

**Open.**  Nothing.

## `si_kind`

- hash: dbf47fd3ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Kind and a,b of a non-lval vreg operand from the symbol table, else SK_NONE.

**Needs.**  1. an lval operand is not a value symbol.

**Checked by.**  1. line 88.

**Tried.**  nothing needed.

**Open.**  Nothing.

## `si_var_vr`

- hash: c5f1f6b350
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The VAR vreg of an operand that is a plain vreg value or an lval STACKOFF slot, else -1.

**Needs.**  1. only the two encodings of a variable as value/slot count; an lval VREG (deref) or a STACKOFF address is not the variable.

**Checked by.**  1. lines 102-106.

**Tried.**  t2/t3 ran lines 100-103, 106; 104-105 reached on loops with a var iv.

**Open.**  The operand's btype is not tested here (si_plain_int_var does).

## `si_is_var`

- hash: ee0ef5992c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when operand o is the variable v as a value.

**Needs.**  1. v >= 0.

**Checked by.**  1. line 112.

**Tried.**  nothing needed.

**Open.**  Nothing.

## `si_plain_int_var`

- hash: 069711f6c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a VAR operand of btype INT32 whose interval is not addrtaken, volatile, float or llong.

**Needs.**  1. o is a variable as value/slot (si_var_vr).
2. int32 width.
3. not aliased by a pointer.
4. not volatile.
5. not float / 64-bit.

**Checked by.**  1. line 117-118.
2. line 118 (operand's btype).
3-5. line 122 (live interval flags).

**Tried.**  t2/t3 (top and bottom tested, var iv/acc, i used after loop) all identical to hosts; an iv or acc of short/char/unsigned type fails line 118 or the TOK_LT test in the caller.

**Open.**  Whether intervals are computed (tcc_ir_get_live_interval non-NULL) at this pass for all vars: not examined; NULL returns 0, which is safe.

## `si_invariant`

- hash: 7bda7888d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when operand o is not written by any instruction in slots lo..hi: an immediate, address, or a TEMP/VAR vreg with no def there.

**Needs.**  1. o is none -> not invariant.
2. a lval operand (memory read) is not invariant unless it is a var slot.
3. var is not addrtaken or volatile.
4. no instruction in [lo,hi] defines the vreg (as VAR slot, VAR vreg, or TEMP vreg).
5. the range covers every slot the rewrite removes (caller).

**Checked by.**  1. line 129.
2. lines 135-140.
3. line 148.
4. loop 151-159 (dest checked for both encodings; stores through a pointer have is_lval dest and cannot name a non-addrtaken var).
5. caller tcc_ir_opt_x86_sum_idiom lo/hi; the walk additionally rejects stores and calls.

**Tried.**  t3: bound equal to the accumulator (f), bound = n0+1 computed in the loop (m), bound a global loaded in the test (k), base as a second pointer var (h), local bound copy (g): all identical to hosts, every line of si_invariant ran (t3) except as listed for t2.

**Open.**  Memory pointed to by a base pointer is not checked here, relies on the walk allowing no store/call. Jump-into-loop entries belong to the open sum-idiom-* reports.

## `si_size_of`

- hash: 886e76f819
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte size of an INT8/16/32 btype, 0 otherwise.

**Needs.**  none beyond the types

**Checked by.**  nothing beyond the types.

**Tried.**  nothing needed.

**Open.**  Nothing.

## `si_log2`

- hash: 41ad668dda
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  log2 of 1, 2, 4; -1 otherwise.

**Needs.**  none beyond the types

**Checked by.**  nothing beyond the types.

**Tried.**  nothing needed.

**Open.**  Nothing.

## `si_skip_nops`

- hash: 0ba32347ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the first non-NOP slot from k stepping by step, or one past the range.

**Needs.**  1. result may be outside [0,next_instruction_index); callers must check.

**Checked by.**  1. Callers: tcc_ir_opt_x86_sum_idiom compares `c <= h` (c may be -1, which is <= h) and `e >= j` (e may reach j); both reject out-of-range.

**Tried.**  nothing needed.

**Open.**  Nothing.

## `si_put`

- hash: 52e25a94dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Overwrites slot `slot` with a fresh quad (op, d, s1, s2) keeping its is_jump_target and line, with a fresh orig_index.

**Needs.**  1. slot's jump-target bit kept (the head is still entered).
2. only operands the op has are pooled; operand_base valid.
3. other per-quad flags (unreachable, no_unroll, align) are cleared on purpose.
4. no side-table (barrel shift) entry of the old quad leaks to the new one.

**Checked by.**  1. lines 386, 409.
2. lines 394-408.
3. memset line 391.
4. barrel-shift state lives with the operands/pool (x86_64 does not produce it); not verified further.

**Tried.**  t2/t3: all 20 lines ran, rewritten loops agree with hosts, including i after the loop.

**Open.**  Only the first slot keeps a jump-target bit; later slots lose theirs (outside jumps into them are the known sum-idiom-jump-into-* reports).
