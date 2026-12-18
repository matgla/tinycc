# source/opt/flat/loop/stack_param_promote.c

## `tcc_ir_promote_loop_stack_params`

- hash: 15d3c72a1b
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For each scalar 32-bit-or-narrower stack-passed parameter that is read inside a loop and never written, copies its home slot into a fresh temp at function entry (instruction 0) and rewrites every read to the temp; returns the number promoted.

**Needs.**
1. The parameter's home is never written anywhere in the function or by anyone else (no store, no address escape, no nested function, no asm output), so one entry copy equals every later read.
2. Every use is a plain by-value read of the whole value: no deref through it (pointer use), no 64-bit/float use, no volatile, and all uses at one width, so one entry copy at that width and signedness serves all.
3. A use in src1/src2/slot3 is a read; an operand that merely names the vreg as a write (dest, in-place) is detected, else the rewrite breaks it.
4. Rewriting src operands as `irop_make_vreg(tx, btype)` loses nothing: no lval, offset, aux flag or other field on the operand matters.
5. The parameter is really stack-passed (argno arithmetic matches AAPCS), or promotion of a register one is harmless.
6. The entry copy at index 0 runs before every use and exactly once: jump/switch/asm-goto/label targets are renumbered, no computed goto, nothing must stay first.
7. The new temp vreg is valid for later passes (intervals, temp counter) however many are promoted.
8. Loop info is not stale when phase 1 reads it (no mutation before it is freed).

**Checked by.**
1. 186 (li->addrtaken, is_volatile, is_struct) plus 227 (is_dest). Nested function writes and `&e` taken: relies on li->addrtaken being set by the frontend, not on a line here.
2. 146-150 (llocal/volatile/non-int btype -> is_deref; mixed width -> is_deref), 227 rejects is_deref.
3. 133-135 (dest only). Slot0 only; ops that write through src or slot3: NOTHING in this function, but no such op was found with a param operand (UMAAL accumulators are TEMP only, umaal_fusion.c umaal_temp_pos).
4. NOTHING (246-270 construct a bare vreg; signedness copied from `is_unsigned`, rest dropped). Not hit by any program, see Tried.
5. 180-189 (argno counting). Struct params count 1 word, a hidden sret and hard-float are not modelled: errors undercount or promote a register param, both harmless on the soft-float target.
6. 168 (IR_FN_IJUMP), loop_detect.c tcc_ir_insert_instructions_before (shifts JUMP/JUMPIF, switch tables, frame scopes; asm-goto labels go through anchored label table).
7. NOTHING here (tcc_ir_get_vreg_temp, 241).
8. 234 frees loops after phase 1, phase 2 does not use them.

**Tried.**
- 3/4 (signedness): sc/(unsigned char)sc, uc/(signed char)uc, short mixes (out/b1.c): the casts are lowered to shifts, never to two loads of different signedness, so the case could not be built: same.
- 1: nested function writing the parameter (out/b2.c), `&e` stored to a global before the loop and inside it (b4.c), asm with "=m" output (b6.c), address escaped by asm before loop (b5.c): same.
- 2/4: `*p`, `p[2]`, `q->b/c/d` field loads, stores through pointer params, in-loop pointer writes (c1.c, h1.c): same; bool/uchar/ushort/long long/float/stack params, variadic named param (c2.c, g2.c): same.
- 6: loop header at instruction 0 with param read first, switch inside, asm goto labels at 0 (d1.c, d2.c): same; computed goto function (i1.c) hits line 169 and is not rewritten; setjmp/longjmp with promoted param (i1.c g): same.
- 3/slot3: MLA/SELECT/STORE_INDEXED shapes with the param as accumulator or value (e1.c, e3.c): lines 264-268 never ran, so slot3 rewriting is unproven.
- 7: 26 promoted stack params at once (g1.c): same. struct by-value and struct-return mixes (h1.c): same. Params used across calls in two loops, param assigned after a call (e2.c): same.

**Open.**
- Slot3 rewrite (264-268) and line 162/173-174 never ran in any program; slot3 rewrite unproven.
- Hard-float ABI (-mfloat-abi=hard) not run: argno counting would over-count and promote register params (believed harmless, unverified).
- Whether li->addrtaken is complete for every way a parameter's address can escape (condition 1) was tested only on nested function, asm and `&p`; other producers belong to the frontend.
- Weak review: all attacks "same", nothing hit.

## `param_seen_at`

- hash: e200eedae4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For quad i, reports whether stack param `penc` appears as dest/src1/src2/slot3; sets *is_dest on a write, *is_deref when the use cannot be served by one entry copy, otherwise records the use operand and width in rep/rep_bt.

**Needs.**
1. Every operand slot that can name the param is scanned (dest, src1, src2, slot 3).
2. A write to the param (dest) is flagged, so it is never cached.
3. A use that reads memory that may change (llocal, volatile) is flagged.
4. A use at a non-32/16/8 width (64-bit, float) is flagged.
5. All cacheable uses agree on width, so the entry copy at rep_bt serves each.
6. All cacheable uses agree on signedness/extension, since the entry copy extends by the last rep's signedness only.
7. is_unsigned/extension of rep is the one the entry copy needs; the rewrite in the caller keeps each use's own is_unsigned.
8. Operand reads stay within the pool (tcc_ir_op_get_src1/2 bound check; slot 3 is not bounds-checked).

**Checked by.**
1. 136-140 (slots by has_src1/has_src2/IROP_A_SLOT3); dest 133-135.
2. 133-135.
3. 146.
4. 147.
5. 149-150.
6. NOTHING (line 149 compares btype only; is_unsigned is not compared).
7. NOTHING (rep = last use at 152; caller 251 copies each use's is_unsigned onto the temp).
8. 1760-1778 for src1/src2; slot 3 line 140: NOTHING (relies on the IROP_A_SLOT3 prop).

**Tried.**
- 6/7: a1.c, b2.c, b3.c: u8/s8/u16 params read in loops through (signed char)/(unsigned char)/(short) casts: same. The front end appears to emit an explicit extension op, so the uses seen here carry one signedness.
- 2: a2.c, b3.c: params modified in the loop (e = e+1, e=g2): same.
- 3/4: a3.c, b1.c: address-taken, 64-bit, float, volatile pointer params: same (excluded earlier by stack_passed or line 147).
- calls in loop: b1.c: same.

**Open.**  Lines 148-150 never ran (mixed-width/deref uses): I could not make the front end emit two different btypes or an llocal use on a stack param, so condition 5 and 3 are untested. Line 135 and slot-3 reads ran only partly. Caller-side logic (span/budget) not reviewed. Weak: 9 programs, no hit, the guarded branches hardly ran.

## `create_assign_instr`

- hash: 60ccbeff09
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial instruction builder: constructs a `TCCIR_OP_ASSIGN` `IRQuadCompact` from `dest_vreg`, `dest_btype`, and `src`, appending both operands to `ir->iroperand_pool`.

**Needs.**  None beyond the types.

**Checked by.**  `stack_param_promote.c`: lines 105-119.

**Tried.**  Not required for trivial builder; exercised by `p29_stack_param_promote.c` (7/7 lines ran, `same`).

**Open.**  Nothing.
