# source/opt/ssa/memory/addr_reassoc.c

## `ssa_opt_addr_reassoc`

- hash: 50a0aa75ba
- status: draft
- report: addr-reassoc-address-taken-param.md
- by: claude-sonnet-5-5, 2026-12-03
- verified: claude-opus-5-5, 2026-12-03: bug1.c and bug2.c judged again, `ar_stable` read; the rest of the card not checked
- kind: reports

**Says.**  Within one basic block, groups LOAD_INDEXED/STORE_INDEXED accesses off one base whose index is `x + c`, `x - c` or `c - x` (same base, x, scale, sign), inserts `B = base +/- (x << scale)` before the first one, and rewrites each member to `B LOAD/STORE_INDEXED #(c << scale)`; returns the number of groups changed.

**Needs.**
1. base and x hold the same value at the inserted B as at every member (no write between the first and a later member).
2. The definitions of base and x dominate the first member, so B can be computed there.
3. B is on every path to every member: no jump target at the position of the first member (insertion moves jumps that target pos past B).
4. All members and B sit in one basic block (no path enters between them).
5. `(base + ((x + c) << s))` equals `(B + (c << s))` in the target's arithmetic: 32-bit wrap on ARM; no 32-bit overflow of `x + c` where the index is sign-extended (LP64).
6. The offset `c << s` fits the immediate of every member's width (ARM -255..4095).
7. Operand roles and widths are kept: members are 8/16/32-bit integer accesses, not 64-bit, complex or float; dest/value operand untouched.
8. Operands are plain vregs: not lval, local, llocal or const; the index add is not a barrel-shift fusion.
9. Insertion keeps the IR consistent: jump targets and switch tables shifted, fresh orig_index, barrel annotation on the new instruction, cfg updated, use chains rebuilt.
10. The sign of `c - x` is carried: `neg` is part of the group key and B subtracts.

**Checked by.**
1. TEMP: 310 `ar_stable` (def_total == 1, 91-93: a phi counts); PARAM: `param_def` 243-262 and `ar_stable` 95-96 only for a PARAM that is the destination of an instruction (also POSTINC's src1, 250). A PARAM written through its address (`&P1` passed to a call, a store through a pointer): NOTHING (bug report addr-reassoc-address-taken-param.md; for a TEMP and VAR: VAR refused at 97).
2. TEMP with one definition used by the first member's index/base: uses are dominated by their single definition; 91-93, 106 (`ar_def`).
3. 298-302 (group whose first member is at the block's start is cancelled).
4. 266-269 (groups are per block, `first_group`), 275.
5. ARM: arithmetic identity, 210 (constant truncated to 32 bits), 211 `o`; LP64: 191 (signed add only), 213.
6. 216 (ARM), 213 (LP64).
7. 157-160, 161-163 (scale 0..3), 340-341 (rewritten to imm offset, scale 0).
8. 81-85 `ar_plain_vreg`, 155, 176 (`tcc_ir_barrel_shift_at`), 186.
9. insert_instr_at (loop_ir_mutate.c:23, jumps, switch tables, fresh orig_index), 385/395 (`tcc_ir_cfg_note_insert`), 396-405 (barrel_shifts grown), 415 (rebuild only when changed, and any insertion implies changes).
10. 199-205, 275-276, 360.

**Tried.**
- 1, PARAM redefined by an instruction between the members (`x += 3`, `*p++`, `p` or `x` assigned in a loop): a1.c f, g; c1.c f5-f7: same, `param_def` catches them.
- 1, redefined by an asm output (`+r`) on ARM and x86 hosts: d1.c, same.
- 1, PARAM modified through its address in the same function (a1.c h, h2; b_h.c, b_h2.c): wrong output but also wrong with `ssa:addr_reassoc` disabled (first bad pass `ssa:guard_collapse`/`ssa:load_cse`), another pass, see load-cse-keeps-load-through-address-taken-param.md.
- 1, PARAM modified by a callee through `&x` / `&p`: HIT, bug1.c, bug2.c, e1.c (g2 with a store through a cast pointer is the same shape).
- 3, 4, groups at a loop header, after `continue`, `goto` into the middle, switch cases and fall-through: c1.c f2-f4, same.
- 5, 6, offsets at the limits -255, -256, 4095, 4096 bytes for byte/short/int, stores and loads, `c - x`: a2.c k-k4, same (117 of 126 lines ran).
- 5, narrow index casts `(unsigned char)(x+200)`, `(short)(x+30000)`: a2.c f, g; the cast is a separate UBFX/SBFX op, so the add is never narrow; same.
- 9, calls with five indexed arguments around FUNCPARAMVAL/CALL: c1.c f, same.

**Open.**  LP64 branch (PTR_SIZE == 8, x86_64) not run: the judge uses the ARM cross only. Uses of `vi->use_count == uses` only decide profitability, not read as correctness. Whether `tcc_ir_vreg_flag_addrtaken_get` is set for parameters at this stage was not checked. setjmp/longjmp, volatile bases and asm goto into the middle of a block were not attacked.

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

