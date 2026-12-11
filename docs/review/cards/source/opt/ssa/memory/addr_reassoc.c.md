# source/opt/ssa/memory/addr_reassoc.c

## `ssa_opt_addr_reassoc`

- hash: 50a0aa75ba
- status: draft
- report: load-cse-keeps-load-through-address-taken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Per basic block, groups LOAD_INDEXED/STORE_INDEXED whose index is `x+c`, `x-c` or `c-x` (same base, x, scale, sign); when at least two index computations die, inserts one `B = base +/- (x << scale)` before the first member and rewrites each member to `[B, #(c << scale)]`.

**Needs.**
1. base and x read the same value at the inserted instruction as at every member (TEMP: single def; PARAM: never redefined, never address-taken, no asm/nested-function write).
2. The inserted instruction is placed where base and x are already defined (first member reads them) and on every path to the other members (not at a block's first slot, which may be a jump target).
3. `base + ((x+c) << s) == (base + (x << s)) + (c << s)`: index arithmetic is 32-bit and wraps like the pointer (ILP32); no narrower-than-int add whose result is truncated.
4. The immediate offset fits the access encoding for every width/signedness (-255..4095).
5. Only members whose index def dies are counted as saving; rewriting a non-dead member stays correct.
6. Stale use/def chains after the first group's rewrite do not make a later group wrongly "dead" (only over-counts uses).
7. Inserted instructions keep jump targets, CFG block indices, switch tables, barrel-shift side table (fresh orig_index) consistent; inserted last-first.
8. Width/btype of members is 8/16/32-bit non-complex; float, 64-bit excluded.

**Checked by.**
1. 314 (ar_stable), 94 (def_total), 100 (param_def, addrtaken), 251-264 (param_def incl. POSTINC pointer). TEMP LOAD_POSTINC/STORE_POSTINC pointer advance is not a def in use_def.c:101, so a TEMP pointer advanced only by POSTINC would look stable; no such IR was seen at this pass (0 POSTINC in dump of s1.c).
2. 305-306 (first member at block start dropped); x/base read by the first member's index (179-189).
3. 214 (32-bit wrap of c), 189-191 (64-bit operands rejected), 180 (barrel-shifted add rejected). Narrow-dest adds: no program reached the rewrite (a cast inserts a separate op), so NOTHING direct.
4. 220-221.
5. 319-332.
6. 320-328 (over-count only, conservative).
7. 389/399 cfg_note_insert, insert_instr_at (fresh orig_index), 351-355 order.
8. 161-164.

**Tried.**
- n2.c, p4.c, q2.c, r1.c, v1.c, s1.c: groups with +/-/c-x indices, byte/short/ushort/int/signed, offsets -255..4095, stores, loops, switch/goto/continue blocks, flags-between: all same, rewrite lines ran (115-121 of 126).
- n1.c: narrow unsigned char/short index adds: same, rewrite not reached (lines 318-347 did not run).
- p1.c, q1.c, p3.c, x1.c: base/x redefined in a loop, address-taken (&a, &x), asm "+r" output on the base, nested function writing a/x, stack-passed params: all blocked by the guards (same, rewrite lines not reached, results correct).
- out/p2.c rejected by judge (ARM asm without expects); its non-asm half is p4.c.

**Open.**  PTR_SIZE==8 path (lines 365-392) not run: ARM only. Line 332 (a group of two or more whose index computations do not die, `dead < 2`) never ran; lines 335, 357, 398 are allocation/insertion failure paths. TEMP pointer advanced only by POSTINC not constructed (no POSTINC exists at this pass in the programs tried). Narrow-destination ADD on the index not reached. Weak on stale-chain interaction between several groups sharing a tvr.

## `ar_plain_vreg`

- hash: 94de86849e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  true when the operand is a plain by-value vreg operand (not lval, local, llocal, const).

**Needs.**  none beyond the types (trivial; "no" only drops a candidate).

**Checked by.**  trivial.

**Tried.**  nothing.

**Open.**  nothing.

## `ar_stable`

- hash: 73f0d05656
- status: draft
- report: addr-reassoc-address-taken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  true when vr reads one value everywhere visible: a TEMP with exactly one def (phi counted) or a PARAM with no def in the function.

**Needs.**  1. TEMP has exactly one definition, phi included.
2. PARAM is never written by an instruction.
3. PARAM is not written through its address (call/pointer store).
4. Any other vreg type (VAR) is rejected.

**Checked by.**  1. line 93 (ssa_opt_def_total counts phi).
2. line 96, param_def[] built in ssa_opt_addr_reassoc (STORE_INDEXED dest excluded, LOAD_POSTINC src1 included).
3. NOTHING (known open report).
4. line 97 returns 0.

**Tried.**  3: known report addr-reassoc-address-taken-param.md, not reproduced. Program out/a1.c (loops redefining x, conditionally negated x, short/unsigned char offsets) at -O1.. judged same, ar_stable lines 92-93,97 partly not reached.

**Open.**  TEMP dominance of the single def over the first member relies on the caller (index use). Lines 92-93 and 97 were not exercised by my one program.

## `ar_def`

- hash: 5db41313e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  returns the single instruction defining TEMP vr, else NULL.

**Needs.**  1. vr is a TEMP.
2. Exactly one definition, phi included.
3. def_instr is valid and current (not stale after earlier rewrites).

**Checked by.**  1. line 103.
2. line 106 (def_total).
3. line 106 checks def_instr >= 0; staleness NOTHING in this function (ssa vinfo assumed rebuilt by engine).

**Tried.**  a1.c: loops with redefined x, same.

**Open.**  Whether def_instr can be stale after an earlier rewrite in the same pass (the pass inserts instructions only after grouping).

## `ar_sext_source`

- hash: 804841e4a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  LP64 only: matches E = SAR(SHL(ZEXT v,32),32) with single-def temps and returns v with the three dests/shift operands recorded in m, else -1.

**Needs.**  1. Each of E, S, Z has one def (ar_def).
2. Both shifts are by exactly 32.
3. The intermediates are plain vregs.
4. v is a plain, non-64-bit vreg (so the chain really is sext of a 32-bit value).
5. v keeps its value up to the member (stability checked by caller via ar_stable on x_vr).
6. v width: a narrower (8/16-bit) v is zero-extended to 32 before ZEXT, so SAR sext of 32 bits is still equal.

**Checked by.**  1. 118,124,130. 2. 122,128. 3. 122,128,134. 4. 134. 5. caller: ssa_opt_addr_reassoc line 310. 6. NOTHING in this function (the narrow v is widened to 32 bits before ZEXT by the front end; judged same, out/x1.c).

**Tried.**  The function is compiled only under PTR_SIZE==8, so the pack's ARM judge says 'did not run'. Rework 2026-12-10: out/x1.c (int, short and signed char subscripts with +c/-c offsets, unsigned index, an indexed store group) judged on x86_64-tcc (`review_pipeline.py eval --func source/opt/ssa/memory/addr_reassoc.c:ar_sext_source`, x86 mode via review_reach.x86_only): same, 20 of 20 lines of ar_sext_source ran. 6: short/signed char v covered by sumshort/sumschar, same.

**Open.**  SAR on an unsigned dest (an explicit `(long)(int)` cast chain written by the user rather than a subscript) not tried.

