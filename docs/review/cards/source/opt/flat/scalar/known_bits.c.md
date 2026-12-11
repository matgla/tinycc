# source/opt/flat/scalar/known_bits.c

## `kb_cmp_fold_sign_branch`

- hash: 287cd76bfb
- status: draft
- report: known-bits-ignores-computed-goto-label.md
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  For a 32-bit `CMP src1,#0` whose next non-NOP instruction is a JUMPIF that is not a jump target, it decides the branch from `src1`'s known sign bit (`kb_cmp_sign_branch_taken`, known_bits.c:1736-1759) and rewrites the pair: always taken -> the CMP becomes NOP and the JUMPIF an unconditional JUMP to the same target; never taken -> both become NOP; undecidable -> nothing changes.  Returns 1 when it rewrote.

**Needs.**
1. Instruction `i` is a CMP with an INT32 `src1` and an INT32, non-symbol, immediate `src2` equal to 0.
2. The known bits `kb_operand` returns for `src1` describe the value `src1` holds on every path that reaches `i`.
3. The instruction that consumes the flags is the next non-NOP after `i` and is a JUMPIF that is not itself a jump target.
4. No jump target sits on one of the NOPs between the CMP and that JUMPIF (`kb_next_nonnop` skips NOPs without looking at their `is_jump_target`).
5. No instruction after that JUMPIF reads the flags the CMP set: both rewrites delete the CMP.
6. The JUMPIF token is one of the six the table knows (0x9c LT, 0x9d GE, 0x9e LE, 0x9f GT, 0x94 EQ, 0x95 NE); any other token must be answered "undecidable".
7. For each sign class (sign known one; sign known zero with another bit known one; sign known zero only) the table's taken / not-taken answer is right for each of the six tokens.
8. Bit 31 of `kz`/`ko` is the sign bit of the value compared, and `ko != 0` means the value cannot be 0.
9. The always-taken rewrite keeps the JUMPIF's target.

**Checked by.**
1. known_bits.c:1769-1772.
2. NOTHING in this function; the caller is meant to: `kb_each_pre` (known_bits.c:866-882) starts a new lattice generation at every block start marked by `ir_opt_mark_block_starts` (source/opt/util/block_scan.c:124), and `kb_operand` answers 0 for an entry of another generation (known_bits.c:600, 637).  The scan does not mark a label that only an indirect jump reaches -> report `known-bits-ignores-computed-goto-label.md`.
3. known_bits.c:1778-1781.
4. NOTHING.
5. NOTHING.  `cef_flag_consumer` (source/opt/flat/scalar/cmp_expr_fold.c:98-107) is the analogous test elsewhere, and `kb_test_zero` calls `kb_fold_fallthrough_setif` (known_bits.c:1493); this function has neither.
6. `kb_cmp_sign_branch_taken` known_bits.c:1739-1758 — every other token falls through to `return -1` — with known_bits.c:1787-1788.
7. known_bits.c:1739-1758; attacked with out/m1.c and out/m2.c (3 sign classes x 6 tokens), judged "same".
8. known_bits.c:1769 (INT32 `src1`) with known_bits.c:1785-1786 (`>> 31`, `ko != 0`).
9. known_bits.c:1791-1794.

**Tried.**
- 4 and 5: 27 dumps (out/b*.dump, p*.dump, g*.dump, m*.dump, r*.dump, t*.dump) scanned with out/scan.awk, scan2.awk, scan3.awk, scan4.awk for a `CMP` whose first flags consumer is a `JMP if` with a second consumer after it, or with a jump target between.  The only shapes found were `CMP;SETIF;SETIF` (out/r1.c) and `CMP;SETIF;JUMPIF` (out/r2.c), plus `TEST_ZERO;JUMPIF;SETIF` and `TEST_ZERO;JUMPIF;JUMPIF`: the frontend puts the flags readers before the branch (source/frontend/gen/expr/cond.c:251-263 emits two JUMPIs for `?:`), so no program reached either condition.  Attacked, not guarded.
- 2: out/h1.c, out/h2.c, out/g2.c, out/g3.c judged "hit"; out/h3.c (the same label reached by a direct `goto L`) judged "same", which is what makes the indirect entry the defect.  With `TCC_DISABLE_PASS=sl_forward` out/h1.c and out/h2.c are still "hit" (this bug alone); with `TCC_DISABLE_PASS=known_bits,sl_forward` both are right.
- 7: out/m1.c and out/m2.c, 18 cases each, judged "same" (26 of 28 lines ran; 1776 and 1781 never ran).
- Positive baseline: out/b7.c folds and is right.  out/b1.c, b2.c, b4.c, b5.c, b6.c, b8.c never reached the fold: the pass is inactive when `max_tmp_pos == 0` (known_bits.c:837), i.e. a function whose only temp is T0.
- Width and signedness of a narrow value: out/n1.c, out/n2.c (signed / unsigned char), out/n5.c, out/n6.c (1-bit signed / unsigned bitfield) judged "same"; out/w1.c, out/w2.c (union: 16-bit store then 32-bit read, and the reverse) judged "same" but ran only lines 1766-1777.

**Open.**
- out/n7.c and out/n8.c (64-bit operand with known-zero low 32 bits) were dropped: my own programs shifted a negative value, the judge said "unclean".  The INT64 guard in `kb_operand` (known_bits.c:607) and `kb_low32_of` are untested from this function.
- The `LOAD` case of `kb_compute` (known_bits.c:727-731) copies the source's known bits without a width mask; out/w1.c and out/w2.c never got past line 1777, so that path is unreviewed here.
- The likely fix in the report was not tried: the tree may not be changed.
- No single-fault reproducer exists: out/h1.c and out/h2.c need this bug and the known `sl-forward-computed-goto-label` at the same time; the isolation runs above are the evidence instead.

## `kb_dest_scalar_compute`

- hash: 6329bf9efa
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-03
- kind: rewrites

**Says.**  For a <=32-bit TEMP destination it seeds SETIF results (bits 31..1 zero), rewrites `x & M` to a copy of x when x is known zero outside M, rewrites SHL/SHR by a constant >= 32 to 0, folds any op whose result is fully known to an immediate ASSIGN, and records kz/ko of the result; returns the number of rewrites.

**Needs.**
1. SETIF result is exactly 0 or 1 in a 32-bit dest (the seed at 1219 is a fact about the instruction, not derived).
2. Operand facts (a_kz/a_ko/b_kz/b_ko) are true: volatile reads, stack slots, immediates, temps of the current generation (helper kb_operand).
3. No operand is INT64/float: the 32-bit lattice would be applied to half a value (and the `!= INT64` tests here are the only guard).
4. AND identity: x has every bit outside the 32-bit mask known zero; mask is a plain immediate (no symbol, no lval); keep and dest have the same btype; dest is not INT64.
5. AND identity: the rewritten `ASSIGN dest, keep` computes the same value as the AND when `keep` is itself an lval operand (a load through a temp).
6. Shift: count is a plain immediate; on ARM a 32-bit SHL/SHR by >= 32 really yields 0 in the backend (TARGET_SHIFT_COUNT keeps the count, line 1330); the instruction with a 32-bit dest and count >= 32 is a genuine 32-bit shift and not a half of a 64-bit shift.
7. Shift with 0 <= amt < 32: the low amt bits (SHL) / high amt bits (SHR) are zero; kb_compute SHL/SHR/SAR formulas are right for a 32-bit value.
8. ADD/SUB: both operands carry facts (1320) and kb_compute's bit loop is right (carry/borrow).
9. LOAD: the load width and signedness are the dest's btype and is_unsigned (1254); a LOAD whose source is volatile gets no facts.
10. `kb_load_feeds_same_slot_store`: when the load feeds a store to the same slot the facts must be dropped exactly when that is unsafe (1232-1246).
11. Fold: (dkz|dko)==0xFFFFFFFF implies dko is the whole value; the removed op has no side effect; `irop_make_imm32(dko)` with a narrow dest btype (INT8/INT16, value sign-extended) materialises the same register value as the original op.
12. Recorded state after each path (gen, kz, ko, has_const/const_val, is_low32, has_stack_off) describes the new dest and nothing older survives.

**Checked by.**
1. NOTHING (1216 only checks the btype).
2. kb_operand 588-641 (volatile: 588; temp generation: 637).
3. caller `known_bits.c: kb_handle_dest` 1455-1458 and `kb_dest_narrow_wide_src` 1144-1199 (a STRUCT-btype source is covered by neither: NOTHING).
4. 1278/1284 (immediate, not sym, not lval, has vreg), 1290 (kz|mask full), 1293 (same btype), 1273-1274 (not INT64).
5. NOTHING (1293 compares btype only; is_lval of keep is not looked at).
6. 1326 (immediate), 1331-1335 (SHL/SHR only, not SAR); the backend semantics: NOTHING; "genuine 32-bit shift": NOTHING (see Tried, b2).
7. 1347-1356 and kb_compute 666-725.
8. 1320 and kb_compute 735-770.
9. 1254 and 1253; volatile through kb_operand 588.
10. NOTHING (1232-1246; the reason for the suppression is not documented and I did not find the case it protects).
11. 1373 (full), 1366-1371 (only the all-ones narrow load is kept); the immediate's register value for narrow btypes: NOTHING; side effects: volatile only (588).
12. 1218-1223, 1301-1306, 1339-1344, 1386-1390, 1393-1404; has_stack_off/has_const cleared by the caller 1441-1442; is_low32 is not reset at 1339-1344 and 1386-1390 (NOTHING; the stale bit only says "these are low-32 facts", which stays true, so I judge it harmless).

**Tried.**  No verdict could be obtained: `DIR/judge` failed four times while linking its coverage compiler (`__gcov_init` undefined: stale instrumented objects in the shared `../oc/work/cov`, not mine to rebuild). Programs below were only inspected with `dump` (IR after known_bits) and objdump; nothing was executed.
- 1: out/b1_setif_and1.c (`(a<b)&1u`, `((a==b)&1u)^3`): the AND became a copy of the SETIF temp; not judged.
- 4: out/b1_and_ident.c (`(x&15)&3`, `3&(x&15)`, `(x&0xF0F0F0F0)&0x00FF00FF`): the IR after known_bits is unchanged. With the tree's `armv8m-tcc` the identity never fired in a dozen variants (`(x>>4)&15`, `(x&-16)&3` went to the fold instead); only `(x&15)&15` became a copy. Either the binary predates lines 1273-1310 or something I did not find blocks it: attacked, result unknown.
- 6: out/b2_shl64_hi.c: `(unsigned)((unsigned long long)u << 33)` is `T6 <-- T5 SHL #33` before known_bits and `T7 <-- #0` after it; -O1/-O2 code returns 0 (expected 14), with `TCC_DISABLE_PASS=known_bits` the code changes too. -O0 and the disabled build also look wrong to me in objdump, so the fault may be in the 64-bit lowering or another pass; unjudged.
- 7/11: out/b1_fold_orand.c (`(x|255)&255` -> `#255`, `((x&1)+1)&~1` -> `#0`, `(x>>8)>>28` -> `#0`, `(x<<8)<<28` -> `#0`), out/b1_addsub.c (ADD/SUB/XOR/SAR chains with partial facts): rewrites as expected in the IR; not judged.
- 9/10/11 with memory: NOT tried (no time left after the judge failure).

**Open.**
- The judge was unusable this session; every line above is "attacked, not guarded" at most. Re-judge the four files in out/ first.
- Identity path (1273-1310) did not fire with the tree binary: check whether `armv8m-tcc` is older than the source.
- The SHL #33 with a (apparently) 32-bit dest coming out of the 64-bit shift lowering (b2): which btype does it carry, and who is wrong.
- `kb_load_feeds_same_slot_store`: what store/load pair it protects, not understood.
- The whole LOAD path (1231-1255, 1366-1372) was reviewed by reading only.
- Re-judged 2026-12-04 once the judge worked again (it was broken in the review: stale coverage objects, then a python without `pexpect`): the 5 programs in out/ are all same; no hit.

## `kb_width_mask`

- hash: 3f95be47f6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the low-bit mask of a sub-word btype (0xFF, 0xFFFF) and 0xFFFFFFFF for every other btype.

**Needs.**  none beyond the types (a "full mask" answer for INT32/INT64/FP is always the safe one).

**Checked by.**  -

**Tried.**  -

**Open.**  nothing.

## `kb_apply_store_width`

- hash: faf042ff09
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Truncates a stored value's known-zero/known-one masks to the width of the store's btype, before `stack_kb_set` records the slot.

**Needs.**
1. `dest_btype` is the width the store really writes (known_bits.c: `kb_store` passes the STORE dest's btype).
2. INT64/FP/STRUCT stores never come here (they invalidate instead).

**Checked by.**
1. known_bits.c: `kb_store` (line 1559).
2. known_bits.c: `kb_store` line 1531-1545 returns before.

**Tried.**  -

**Open.**  nothing.

## `kb_apply_load_width`

- hash: 90991ab441
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Narrows a slot's known bits to the loaded btype's width and fills the upper bits: all known-one-free (zero) when unsigned, by the sign bit (known one -> all ones, known zero -> all zeros) when signed.

**Needs.**
1. `btype`/`is_unsigned` are the LOAD dest's own type and signedness (a narrow load extends by its own signedness).
2. The slot kb describes the low `width` bits of what is loaded: a wider slot read narrower is fine, a narrower store was already masked by `kb_apply_store_width`.
3. Partial sign bit (neither kz nor ko holds it) leaves the upper bits unknown.
4. `kz` and `ko` never both set in the sign bit.

**Checked by.**
1. known_bits.c: `kb_dest_scalar_compute` lines 1241 and 1254 (`irop_get_btype(dest)`, `dest.is_unsigned`).
2. known_bits.c: `kb_apply_store_width` + `stack_kb_set` (same offset key); a load at a different offset finds no entry (`stack_kb_lookup` line 338).
3. line 116-119 (`else` leaves both as they are).
4. NOTHING (not checked; the lattice never produces overlapping masks).

**Tried.**  4: p20.c, p24.c (unsigned char 200, signed char -56, short -300, unsigned short, union byte/half/word overlays, sign-extend then shift) — same.

**Open.**  nothing.

## `vreg_addr_lookup`

- hash: 0d6ae48459
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Answers whether vreg `vr` currently holds `Addr[StackLoc[off]]` for a tracked TEMP or VAR, and gives that offset.

**Needs.**
1. The entry belongs to the current basic block (`gen == current_gen`), so a definition on another path is never used.
2. `pos <= max_*_pos` guards the array index.
3. Every redefinition of the vreg in the current block updates or clears the entry.
4. A "no" is always safe.

**Checked by.**
1. line 135 and 146.
2. line 135 and 146 (`pos` is unsigned-decoded; `>= 0` holds).
3. TEMP: `kb_handle_dest` line 1441 clears `has_stack_off` on every non-address def; VAR: `kb_dest_track_var_addr` else-branch — but only for a non-lval dest (`kb_handle_dest` line 1430). NOTHING for a VAR whose home is written by a STORE (dest lval).
4. lines 141, 154.

**Tried.**  3: p5.c, p5b.c (`int *p = &a; int **q = &p; *q = &b; return *p;` with and without later stores to `a`) — same; in both the VAR address fact was never recorded (lines 912-914 did not run), so the stale-entry path was not reached.

**Open.**  whether a VAR can get `var_addr` from a register def and later be written through its home inside one block.

## `kb_is_direct_stackoff`

- hash: f1950d6adf
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Predicate: `op` is a frame slot named directly (tag STACKOFF, local, no vreg) used as a value (`is_lval` 1) or as an address (`is_lval` 0).

**Needs.**  none beyond the types ("no" is always safe).

**Checked by.**  -

**Tried.**  -

**Open.**  nothing.

## `kb_lval_stack_off`

- hash: 970e121ae1
- status: draft
- by: GLM-5.4 (low), 2026-12-05
- kind: fact
- report: none

**Says.**  Resolves a memory operand (a STORE dest or LOAD src) to the frame offset it accesses, when it is a direct slot or a dereference of a vreg tracked as holding a frame address.

**Needs.**
1. A direct slot gives the access address itself (line 170).
2. A vreg named through its STACKOFF home with `is_lval` reads its own value, not memory (line 179 returns "no"); must agree with `kb_vreg_value_of` (line 200-202).
3. Any other lval vreg is `*vreg`: the offset is valid only if the vreg still holds the address (via `vreg_addr_lookup`).
4. "No" makes the caller invalidate everything (`kb_store` line 1572).

**Checked by.**
1. line 168-171.
2. lines 179-180, mirrored by `kb_vreg_value_of` lines 200-202 (same tag/lval/llocal test, VAR type added there).
3. lines 181-186.
4. known_bits.c: `kb_store` line 1572, `kb_store_indexed` line 1608.

**Tried.**  -

**Open.**  nothing.

## `kb_vreg_value_of`

- hash: 040ddaaf3f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the vreg whose own value `op` reads, or -1 when `op` dereferences it or names no vreg.

**Needs.**
1. Non-lval operand: the vreg's value (line 198-199).
2. VAR through its STACKOFF home with `is_lval`: its own value (line 200-202); must agree with `kb_lval_stack_off` line 179.
3. Every other lval is a dereference -> -1.

**Checked by.**
1. line 198.
2. line 200-201 (same test as `kb_lval_stack_off` 179; only VAR is admitted here, so a TEMP through its home is treated as a deref by both: lookup then fails on the TEMP's `has_stack_off`).
3. line 203.

**Tried.**  -

**Open.**  nothing.

## `kb_base_stack_off`

- hash: 3f554e9591
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Resolves the base operand of an indexed store to a frame offset (direct slot address, or a tracked address vreg).

**Needs.**
1. Direct slot base used as address (`is_lval` 0) -> its offset (line 214-217).
2. Otherwise `kb_vreg_value_of` must not answer for an operand that is a real dereference (else the base would be the pointee's offset, not the pointer's).
3. "No" makes `kb_store_indexed` invalidate everything.

**Checked by.**
1. line 214-217.
2. `kb_vreg_value_of` line 203.
3. known_bits.c: `kb_store_indexed` line 1608-1611.

**Tried.**  -

**Open.**  lines 216-217 never ran in my programs: no STORE_INDEXED with a direct frame base exists at this pass (constant indices are folded into a plain STORE earlier).

## `kb_value_is_stack_addr`

- hash: 21596ccf18
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Predicate: the value of `op` is a frame address (direct `&slot`, or a tracked TEMP/VAR holding one).

**Needs.**
1. Every way a frame address can be an argument or a stored value is recognised; a miss lets a slot constant survive a call that may write through it.
2. A false "yes" is only a lost optimisation.

**Checked by.**
1. direct slot: line 230; tracked vreg: line 233 through `vreg_addr_lookup`. NOTHING for an address carried by anything else: arithmetic on an address temp, a TEMP/VAR chosen by a branch (`c ? &a : &b`), a dereference of a pointer to a pointer — `irop_get_vreg(op)` is used, not `kb_vreg_value_of`, so a lval operand (real deref) whose vreg happens to be tracked answers "yes" (safe).
2. by construction.

**Tried.**  1: p17.c (`gpp[0] = &a` then a call writing through it), p22.c, p22b.c, p22c.c (`w(c ? &a : &b)`, pointer VAR set in either branch, `w(pa ?: pb)`) — same. In all of them no slot fact existed at all: with the address live across the call the earlier passes leave the stores as derefs of unresolved pointers, so `stack_kb_set` never ran. Arithmetic on the address: open reports `known-bits-call-ignores-indexed-stack-address`, `known-bits-var-address-lost-over-call`.

**Open.**  whether a program can have both a resolved slot store and a select-of-addresses call argument in one block; the conditional-address path is not named by the open reports, but I did not reach it.

## `kb_call_exposes_stack_addr`

- hash: 28da2756ee
- status: draft
- report: known-bits-asm-address-escape.md, known-bits-call-ignores-indexed-stack-address.md, known-bits-var-address-lost-over-call.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Predicate: some argument of the call at `call_i` is a frame address, so the callee may write the frame.

**Needs.**
1. `argc` decodes the real argument count and every argument is visited (lines 242-251).
2. Each argument that is a frame address is recognised by `kb_value_is_stack_addr` (its Needs 1).
3. An address hidden inside an aggregate argument is not an argument: covered only because storing it into the aggregate sets `stack_addr_escaped` (`kb_store` line 1527) and the flag is sticky.

**Checked by.**
1. line 242, 244.
2. line 248; the gap is `kb_value_is_stack_addr`'s.
3. known_bits.c: `kb_store` line 1526-1527; flag never reset (only assignments are `= 1`).

**Tried.**  - (report exists for 2.)

**Open.**  the aggregate case (3) was reasoned, not run.

## `kb_operand_depends_on_tmp`

- hash: 3d1885cbb3
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Predicate: operand `op` is, or is computed (in `[start, end]`) from, the temp `root_vr`.

**Needs.**
1. The def of a temp found by the backward scan is its last def before the use (scan is backward, stops at the first non-lval def).
2. An operand that is a lval use of the temp (`*T`) counts as a dependency (line 259-261, before any lval test).
3. A def whose op has no src1/src2 (call, asm, load address not in src1) yields "no" — safe only if that op cannot read the temp; a false "no" is what `kb_load_feeds_same_slot_store` relies on.

**Checked by.**
1. line 265 (backward loop), 270.
2. line 259-261.
3. line 275-281: has_src1/has_src2 gate; NOTHING for FUNCCALL*/INLINE_ASM operands.

**Tried.**  3: p24.c (store value `t + 1`, `t` through one temp) — same.

**Open.**  a call or asm between the load and the store reading the temp: `kb_load_feeds_same_slot_store` stops at the call first (line 310-313), so the "no" is not reached there.

## `kb_load_feeds_same_slot_store`

- hash: 51382f1aee
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Predicate: the LOAD at `load_i` reads slot X and, within the next 8 instructions and without an intervening jump or call, a STORE to the same slot X writes a value that depends on the load's dest temp.

**Needs.**
1. Load src and store dest resolve to the same offset (lines 295, 319-321); different widths at the same offset are the same slot.
2. A control-flow transfer or call between them ends the scan with "no" (line 310-313).
3. The store found is the first one to that slot; an earlier store to the slot through an unresolvable address is not seen — but that only gives "no".
4. The 8-instruction window: a dependency established later than `load_i + 8` gives "no".
5. In the caller, "yes" only drops a *partial* kb of the load temp (`kb_dest_scalar_compute` 1236-1246); a fully known load keeps its kb.

**Checked by.**
1. lines 295-297, 319-321.
2. lines 310-313.
3. lines 314, 321-322.
4. line 301-303. NOTHING.
5. known_bits.c: `kb_dest_scalar_compute` lines 1241-1242.

**Tried.**  4 and 5: p24.c `q`, p25.c `q1`-`q4` (`t = s.a; s.a = t + 1;` with uses of `t` after the store; dependency inside the window, behind a volatile read, and 6 instructions later so that the window is exceeded; `t` with partial and with known bits) — same.

**Open.**  what the suppression guards against is not written down; the out-of-window and behind-a-call shapes (not suppressed) did not break, so either the guard is unnecessary or I did not hit the consumer it protects.

## `stack_kb_lookup`

- hash: 527991fb25
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the known bits recorded for frame offset `off` in the current block, or 0 when there is none.

**Needs.**
1. `gen == current_gen` (line 338) so a slot invalidated or written on another path is never read.
2. Exact-offset key: a load at `off+k` finds nothing (safe); a wider load of a narrower store reads unknown upper bits.
3. "No" is safe.

**Checked by.**
1. line 338.
2. line 338; `kb_apply_store_width` masks a sub-word store.
3. by construction.

**Tried.**  -

**Open.**  nothing.

## `stack_kb_const32`

- hash: f74782e404
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the 32-bit constant of slot `off` when every bit of it is known.

**Needs.**
1. `stack_kb_lookup` is valid (its Needs 1-2).
2. `(kz | ko) == 0xFFFFFFFF` means every bit is known; `ko` is then the value.
3. For a 64-bit read both halves come from the same block (same `current_gen`).

**Checked by.**
1. line 352.
2. line 354-356.
3. known_bits.c: `kb_operand_const_u64` lines 436-437 (same `current_gen`).

**Tried.**  -

**Open.**  lines 356-357 (the constant answer) never ran in my programs: the pass reached the const path only through immediates.

## `kb_apply_const_width`

- hash: f098febf62
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Truncates `v` to `btype`'s width and extends it to 64 bits by `is_unsigned` (zero) or the sign bit.

**Needs.**
1. `v` holds the slot's / temp's low bits as a bit pattern (a slot value is a masked pattern; an immediate is not passed here — `kb_operand_const_u64` reads immediates raw).
2. `btype` and `is_unsigned` are the operand's own.

**Checked by.**
1. known_bits.c: `kb_operand_const_u64` lines 450 and 465 (slot `const_val` / `tmp_kb.const_val`, both masked patterns).
2. same lines (`op->is_unsigned` through the pointer).

**Tried.**  -

**Open.**  only the INT32 arm ran (p20.c, p24.c); INT8/INT16 arms (lines 369-378) did not run because sub-word slot reads were folded by `kb_dest_scalar_compute` first.

## `kb_make_const_operand`

- hash: cba2b34e19
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Builds an immediate operand holding `val` for `btype`: an IMM32 when not INT64 or when the value fits in 32 bits, else a pooled I64.

**Needs.**
1. `val` is already truncated/extended to `btype`'s width (the caller does that: `kb_const_compute` mask, `kb_apply_const_width`).
2. INT64 values outside int32 range use the pool (line 477).
3. The caller sets `is_unsigned` afterwards (`kb_dest_try_const_fold` line 1006, `kb_cmp_fold_lval_operands`).

**Checked by.**
1. known_bits.c: `kb_const_compute` lines 531-534; `kb_operand_const_u64` 450/465.
2. line 474-478.
3. known_bits.c: `kb_dest_try_const_fold`, `kb_cmp_fold_lval_operands`.

**Tried.**  -

**Open.**  lines 474-478 (INT64) never ran in my programs.

## `stack_kb_set`

- hash: d51133a768
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records (`kz`, `ko`) for frame offset `off` in the current block, replacing an existing entry for `off`.

**Needs.**
1. An existing entry for the same `off` is updated in place whatever its gen (line 544: no gen test, so a stale entry is overwritten, not duplicated).
2. A full table drops the fact (safe: nothing is recorded).
3. Overlapping other offsets were invalidated by the caller first.

**Checked by.**
1. line 544-549.
2. line 552.
3. known_bits.c: `kb_store` line 1552 (`kb_invalidate_overlapping_slots(.., 1)`).

**Tried.**  -

**Open.**  nothing.

## `stack_kb_invalidate_all`

- hash: 9fee462179
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks every tracked slot invalid (gen 0).

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  -

**Open.**  nothing.

## `stack_kb_rebase_gen`

- hash: 610582ad4a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Carries the slots of the previous block over into the new block by renaming their generation.

**Needs.**
1. Only called when no store happened since the last block start and the block start is not a back-edge target (`kb_each_pre` line 875) — then the facts equal those on every path entering the block.
2. `new_gen` is never 0.

**Checked by.**
1. known_bits.c: `kb_each_pre` lines 875-879 (every STORE/call/barrier sets `stack_dirty_since_split`).
2. `kb_each_pre` line 874 (`current_gen++` from 1).

**Tried.**  -

**Open.**  nothing; since a store always sets the dirty flag, a fact can only survive a block start in a block that has no fact, so the rebase is empty in practice.

## `kb_begin`

- hash: 8f8791818d
- status: draft
- report: known-bits-ignores-computed-goto-label.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Allocates the pass state: the highest TEMP/VAR position, the block-start marks, and the set of back-edge targets (JUMP/JUMPIF targets at or before the jump, `asm goto` labels).

**Needs.**
1. `max_tmp_pos`/`max_var_pos` cover every dest vreg of the function (lines 822-837), so later `pos <= max` tests index inside the arrays.
2. Every back-edge target is marked (lines 850-859), so `kb_each_pre` invalidates there.
3. Every other way into a block is a block start (report: a label only `goto *p` reaches).
4. `active` is 0 when there is no TEMP, so the array is not allocated and never read.

**Checked by.**
1. lines 822-837.
2. lines 850-859; NOTHING for an entry reached by a switch table / label address that is not a back-edge (the entry itself is the open report's condition).
3. report.
4. lines 837-842.

**Tried.**  -

**Open.**  lines 857-859 (`asm goto` back-edge) never ran.

## `kb_each_pre`

- hash: 9e58020c3c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  At each block start: bumps the generation (all TEMP/VAR facts die) and either invalidates all slots (a store happened since the last split, or a back-edge target) or carries them over.

**Needs.**
1. Runs before every instruction that begins a block (`i != 0` and the mark; instruction 0 needs no reset).
2. `block_start_seen[i] == block_gen` is the mark `ir_opt_mark_block_starts` wrote with this state's `block_gen`.
3. The TEMP/VAR facts die here only; a fact made before a join is never used after it.

**Checked by.**
1. line 871; the driver calls `_each_pre` for every index (comment line 864).
2. `kb_begin` line 846 (same `block_gen`, same array).
3. line 874 (`current_gen++`), read sites test `gen == current_gen`.

**Tried.**  1: p22.c, p22b.c, p23b.c, p25.c `q4` (joins after branches, loop-free) — same.

**Open.**  nothing.

## `kb_end`

- hash: cf1bf0ff33
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Frees the pass state.

**Needs.**  none beyond the types (`tcc_free(NULL)` is allowed for the arrays an inactive state never allocated).

**Checked by.**  -

**Tried.**  -

**Open.**  nothing.

## `kb_dest_track_var_addr`

- hash: 00f1ee74bd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records that a VAR dest now holds `Addr[StackLoc[off]]` (ASSIGN/LEA of a direct slot address), or clears the VAR's address fact on any other def.

**Needs.**
1. Runs for every non-lval def of a VAR (caller's test) so a VAR never keeps an address fact across a redefinition.
2. Only a direct slot address is recorded (line 910), so `&a + k` never becomes a fixed offset.
3. A VAR written through its home (lval dest) is not a def seen here — the fact must then be stale-safe.

**Checked by.**
1. known_bits.c: `kb_handle_dest` lines 1430-1431.
2. line 909-910.
3. NOTHING (`kb_handle_dest` line 1430 skips lval dests).

**Tried.**  3: p5.c, p5b.c, p22b.c (`int *p = &a; int **q = &p; *q = &b;` then a use of `p` or a call on `p`) — same; in these the VAR fact was never recorded (lines 912-914 did not run), so the stale path was not reached.

**Open.**  the stale-home-store path: needs a VAR that gets the fact from a register def and is then stored to through a pointer inside one block; I did not find a program where the first part happens except in p20.c/p24.c (struct pointers), where no home store follows.

## `kb_dest_track_tmp_addr`

- hash: 4fd036895b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records that a TEMP dest holds `Addr[StackLoc[off]]`: a direct LEA/ASSIGN, an ASSIGN copy of another address temp, or ADD/SUB of an immediate on one; returns 1 when recorded.

**Needs.**
1. First branch: source is a direct slot address (`is_lval` 0) (line 930-931).
2. Copy branch: the source reads a vreg that currently holds an address (line 945, `kb_vreg_value_of`).
3. ADD/SUB branch: the immediate is a real immediate (`!is_lval`, not a symbol), the left operand is an address, and the result is computed in 64 bits with an INT32 range check (lines 957-977).
4. The ADD/SUB immediate is the byte delta the op really adds (pointer arithmetic already scaled).
5. The left operand is the address and the right the delta (not `k + p`).
6. The dest's btype is pointer-sized: the 64-bit `delta` matches what the 32-bit op computes.

**Checked by.**
1. line 930-931.
2. line 945.
3. line 957-958, 964-968.
4. NOTHING (depends on what earlier passes emit for `p + 1`).
5. NOTHING (`k + p` would need `s1` immediate: then `kb_vreg_value_of(s1)` is -1 and nothing is recorded, which is safe).
6. line 968.

**Tried.**  4: p24.c (`pw->h[1]`, `pw->b[1]`, `(short *)&pp->a` — member offsets added to a struct base) — same.

**Open.**  nothing.

## `kb_low32_of`

- hash: 6b9f1fc0c0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the known bits of the low 32 bits of a 64-bit operand: an immediate's low word, or a TEMP carrying the `is_low32` fact in the current block.

**Needs.**
1. Immediate: not a symbol, not an lval (line 1047).
2. TEMP: current block and `is_low32` set (line 1059-1060); a TEMP whose kz/ko are the low word of a 64-bit *constant* (`kb_dest_try_const_fold` 1032-1033, no `is_low32`) is refused.
3. `sp <= max_tmp_pos` bounds the index.

**Checked by.**
1. line 1047.
2. line 1060.
3. line 1059.

**Tried.**  -

**Open.**  nothing.

## `kb_dest_track_wide_dest`

- hash: 28001dda53
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For an INT64 dest: records the low 32 bits' known bits through SHL by >= 32, ADD/SUB, ASSIGN and ZEXT of operands `kb_low32_of` knows; every other wide (INT64/FP/STRUCT) dest clears the TEMP's fact.

**Needs.**
1. SHL >= 32: low 32 bits are all zero, for any shift count a 64-bit SHL accepts (line 1082-1088).
2. ADD/SUB: low 32 bits of the result depend only on the low 32 bits of the operands; an operand `kb_low32_of` refuses is treated as fully unknown (line 1094-1098).
3. ASSIGN/ZEXT from a TEMP with `is_low32` keep the fact (line 1115); a source that is a 64-bit constant or anything else clears it (line 1126).
4. The result is flagged `is_low32` so no 32-bit consumer mistakes it for the whole value.

**Checked by.**
1. line 1082.
2. lines 1095-1098.
3. line 1115, 1126.
4. lines 1088, 1107, 1121; consumers: `kb_low32_of` line 1060, `kb_dest_narrow_wide_src` line 1165.

**Tried.**  2: p2.c (`((uint64_t)x << 32) + 5` shifted right and truncated) — same.

**Open.**  `kb_dest_narrow_wide_src` (not in this group) replaces a 64-bit source by its known low word in a 32-bit SHR/SAR: right only if such an op truncates before shifting. p2.c did not produce that shape (the SHR dest was 64-bit), so it is untested.

## `kb_handle_dest`

- hash: fcfd54d1fb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Dispatches one dest-bearing instruction: tracks VAR addresses, then for a TEMP dest either records an address fact or computes/folds the dest's known bits.

**Needs.**
1. Ops without dest are ignored (line 1417).
2. A lval dest (a STORE through a vreg) is not a def of the vreg's value: no VAR/TEMP fact is touched (line 1430, 1433).
3. `s1_raw`/`s2_raw` are `IROP_NONE` when the op has no such source, so `kb_is_direct_stackoff(IROP_NONE, 0)` is false (IROP_NONE reads as not local only through the tag test; `irop_get_vreg(IROP_NONE) < 0` holds).
4. Order: address tracking first (an address temp never gets value bits), then const fold, then wide, then narrow, then scalar; each consumes or falls through with consistent state.
5. `dpos <= max_tmp_pos` (guaranteed by `kb_begin`).

**Checked by.**
1. line 1417-1418.
2. line 1430, 1433.
3. line 1422-1423; `kb_is_direct_stackoff` line 159-160: `IROP_NONE` has raw tag 7, not STACKOFF — so false. NOTHING tested.
4. lines 1438-1439, 1450-1452, 1454-1458, 1460-1462, 1464.
5. `kb_begin` lines 822-837.

**Tried.**  3: every program (ops with one source: ASSIGN, LOAD, SETIF run through here) — same.

**Open.**  nothing.

## `kb_next_nonnop`

- hash: 2237f7faa4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the index of the first non-NOP instruction at or after `from`, or `n`.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  -

**Open.**  nothing.

## `kb_invalidate_overlapping_slots`

- hash: 968be68a81
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Invalidates every tracked slot whose 4-byte footprint `[off, off+4)` intersects the written range `[off, off+width)`; with `exclude_exact` the slot starting exactly at the write offset is kept.

**Needs.**
1. Tracked slots are 4 bytes at `slot.off` (INT64 slots are never tracked; sub-word stores keep the 4-byte key).
2. The write width is the store's real width (`ir_opt_store_btype_size_bytes`, 4 for FP32, 8 otherwise in the INT64 path).
3. `exclude_exact` is used only when the caller then rewrites or invalidates the exact slot (line 1565-1567).
4. A write range past INT32_MAX does not wrap (`off + width`): frame offsets are small negatives.

**Checked by.**
1. known_bits.c: `kb_store` lines 1531-1545 (INT64/FP64 never recorded), `kb_apply_store_width` (mask only).
2. known_bits.c: `kb_store` lines 1540-1541, 1548-1550, and `kb_store_indexed` line 1605.
3. known_bits.c: `kb_store` lines 1560-1567.
4. NOTHING.

**Tried.**  1-3: p20.c, p24.c `m`, `n` (short and byte stores into a word slot, word store after byte store, 64-bit member next to a 32-bit one) — same.

**Open.**  nothing.

## `kb_fold_fallthrough_setif`

- hash: 576df8541b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  After `kb_test_zero` removed a never-taken `JUMPIF` on a provably nonzero value, rewrites the next SETIF (NE -> 1, EQ -> 0) that reads the same flags into an ASSIGN of a constant.

**Needs.**
1. The SETIF is the first non-NOP after the removed JUMPIF (line 1495) so nothing rewrote the flags in between.
2. The SETIF is not a jump target (line 1499): its flags must come from the TEST_ZERO on every path.
3. The token is NE (0x95) or EQ (0x94) — only those two follow a zero test; any other token is left alone (line 1502-1504).
4. The value tested is nonzero on the fall-through path (caller: `ko != 0` and the removed branch was the EQ one).
5. The SETIF dest type is an integer; `irop_make_imm32` with that btype materialises 0/1 correctly.
6. A second flag reader after this SETIF (another SETIF on the same flags) is not folded and now reads dead flags.
7. The JUMPIF that was removed was itself not a jump target (caller line 1653).

**Checked by.**
1. line 1495-1497.
2. line 1499.
3. line 1501-1504.
4. known_bits.c: `kb_test_zero` line 1651-1652, 1660, 1685-1690.
5. line 1506 (btype of the dest).
6. NOTHING.
7. known_bits.c: `kb_test_zero` line 1653.

**Tried.**  6: p23.c, p23b.c (`if (x) r = 1; else r = 2;` and `x ? a : b` on a value with known bits, followed by `(x != 0)`, `(x == 0)`, `!x` readers) — same; line 1501-1509 did not run (the folded TEST_ZERO shape needs a slot fact and the branch code used a register VAR), so the second-reader case is untested.

**Open.**  6: the front end emits one CMP per reader in my programs; whether a CMP/TEST_ZERO with two SETIF readers reaches this pass (after CSE) is not known.

## `kb_cmp_fold_const_eq_neq`

- hash: 7110d87b2c
- status: draft
- report: known-bits-ignores-computed-goto-label.md, known-bits-asm-address-escape.md, known-bits-call-ignores-indexed-stack-address.md, known-bits-var-address-lost-over-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For a 32-bit `CMP x, #C` (C != 0) followed by `JUMPIF EQ/NE`, where a known bit of x contradicts C, it removes the CMP and turns the branch into a JUMP (NE) or a NOP (EQ).

**Needs.**
1. Both operands are 32-bit, and C is a plain number, not a symbol.
2. Every bit in kz/ko is true of the value x has at this CMP, on every path that reaches it.
3. A TEMP's bits describe its latest definition, including any narrowing to the TEMP's width.
4. A stack slot's bits are dropped by every write to any of its bytes (store, call, asm, atomic, block copy).
5. A volatile x is not folded, so the read stays.
6. The JUMPIF reads this CMP's flags: it is the next real instruction and no other path enters between the two.
7. Nothing else reads these flags after the JUMPIF, on either successor, because the CMP is deleted.
8. The token is EQ or NE, and the rewritten JUMP keeps the JUMPIF's target.

**Checked by.**
1. 1818-1820.
2. `known_bits.c: kb_each_pre` (new generation per block, relies on `ir_opt_mark_block_starts`). A computed goto entry is an open report.
3. `known_bits.c: kb_handle_dest` and its phases for redefinition. Narrowing: NOTHING seen for a non-LOAD op with an INT8/INT16 dest (`kb_dest_scalar_compute` applies `kb_apply_load_width` to LOAD only).
4. `known_bits.c: kb_store, kb_store_indexed, kb_call, kb_barrier`. NOTHING for a non-STORE op with an lvalue stack dest (`kb_handle_dest` returns without invalidating). Escape gaps are open reports.
5. `kb_operand` line 588.
6. 1831-1833 for the JUMPIF itself. NOTHING for a jump target on a skipped NOP between CMP and JUMPIF.
7. NOTHING. It relies on each CMP having one reader before this pass; the source says `redundant_cmp` shares flags only after register allocation (not verified in the pipeline).
8. 1838-1849.

**Tried.**  Every judged file was "same". "Ran" is the number of the function's 35 lines that ran.
- 3: casts to `unsigned char`/`signed char`/`unsigned short` through named locals (p1, 11 ran: stopped at the guard, proves nothing).
- 3: the same casts in expressions and narrow union reads (p3, 15 ran: no contradicting bit, no fold).
- 3: bitfields, masks, shifts, switch on a masked value, 64-bit low word (p4, 32 ran: folds in both directions).
- 3: ternary and `&&` values, loop counter bits, 64-bit shift low word (p7, 30 ran).
- 4: byte and halfword overwrite of a word (p2, 15 ran: no fold).
- 4: atomics, memset, overflow builtin, struct return, call result, va_arg, float and 64-bit overwrite, variable index (p5, p6, 11 ran: never got past the guard).
- 2: asm goto, switch fallthrough, loop back edge, conditional store (p8, 11 ran: never got past the guard).
- 6, 7: no program built that makes the condition false; the front end's switch lowering emits one CMP per branch in the lines read (`switch.c: gcase`).

**Open.**
- Weak on stack slots: no program is shown to have folded a CMP whose x is a stack slot.
- 7 was not checked against every pre-RA pass or the 32-bit lowering of 64-bit compares. The sibling `kb_cmp_fold_sign_branch` has the same shape.
- Lines 1834 and 1843 (the two refusals after the contradiction test) ran in no program.

## `kb_cmp_fold_lval_operands`

- hash: cb527eb1a0
- status: draft
- report: known-bits-stale-var-addr-after-memory-write.md, known-bits-escape-later-in-loop-ignored-by-call.md, known-bits-asm-address-escape.md, known-bits-call-ignores-indexed-stack-address.md, known-bits-ignores-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces each lvalue operand of a CMP whose stack slot (direct, or through a TEMP/VAR holding its address) is fully known with an immediate.

**Needs.**
1. The pointer VAR/TEMP used for `*p` still holds the recorded slot address.
2. The slot's recorded value survives every write that can reach the CMP (store, call, asm, any path).
3. The operand reads the slot itself, not what the slot points at (llocal) and not a vreg's own value.
4. The access is not volatile.
5. The immediate has the read's width and signedness; a 64-bit read takes both halves.
6. A narrower or overlapping store drops or narrows the slot's fact.
7. Float, struct and complex values are not read as integers.
8. Every flag reader sees the same flags after substitution.

**Checked by.**
1. TEMP: generation test, line 135. VAR: generation test, line 146, but NOTHING for writes through memory (report 1).
2. NOTHING for an escape later in a loop (report 2); asm, indexed address and computed goto are the older open reports.
3. Line 179 for a vreg's own value. NOTHING for is_llocal with no vreg: `kb_is_direct_stackoff` (line 157) does not test it.
4. Line 427.
5. Lines 433-450 and 1723-1728 (`imm.is_unsigned`, `kb_make_const_operand`).
6. `known_bits.c: kb_store` (`kb_invalidate_overlapping_slots`, `kb_apply_store_width`); `stack_kb_const32` line 354 requires all 32 bits.
7. Lines 1715-1716 for float and struct; NOTHING for complex with an integer btype.
8. Substitutes an equal value, so the flags are unchanged (follows from 1-7).

**Tried.**
- 3 (llocal): no program built that produces a vr<0 llocal CMP operand.
- 5: `out/i.c` (64-bit, signed and unsigned compare) same, fold ran. `out/h.c`, `out/p.c` (narrow reads) same, but the fold did NOT run: narrow immediates are untested.
- 4: `out/p.c` volatile cast, same, fold did not run.
- 7 (complex): not tried.

**Open.**  Narrow-width rewrite (lines 1723-1729 with INT8/INT16) never executed. `sl_forward` also miscompiles the report 1 programs and was not analysed.

## `kb_const_compute`

- hash: 90e58eec36
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Folds ASSIGN/LOAD/ZEXT/ADD/SUB/MUL/AND/OR/XOR/SHL/SHR/SAR of constant operands into `*out`, cut to 64 bits for an INT64 dest and otherwise to 32 bits sign-extended to 64; returns 0 for other ops and refused shift counts.

**Needs.**
1. `a` and `b` are each operand's value, extended by the operand's own width and signedness.
2. ZEXT zero-extends from the source width.
3. A shift count outside [0, width) is not folded.
4. The operation's width is that of the dest: a right shift of a source wider than the dest must not drop the source's high half.
5. A 64-bit right shift of a 32-bit operand sees the right high half.
6. A dest narrower than 32 bits gets the value cut to its width wherever it is read.
7. A 64-bit dest keeps all 64 bits; a 32-bit dest keeps 32.
8. The dest is an integer (a float or struct dest must not be masked as a 32-bit integer).
9. The op is computed with C's wrapping semantics, without host undefined behaviour.

**Checked by.**
1. known_bits.c: kb_operand_const_u64 (lines 431-465) for memory and TEMP; immediates are read raw (line 417).
2. Lines 499-506.
3. const_eval.c: ir_opt_const_binop (`v2 < 0 || v2 >= width`), return at line 523.
4. NOTHING (line 484 looks at dest_btype only).
5. NOTHING here; relies on 1 and on the front end converting the operand first.
6. NOTHING here (line 532 treats INT8/INT16 as 32 bits); readers that go through kb_apply_const_width cut it.
7. Lines 484-485, 531-533.
8. NOTHING here; kb_operand_const_u64 refuses float and struct immediates and memory operands (lines 408, 446), not TEMPs.
9. const_eval.c: ir_opt_const_binop (unsigned arithmetic for ADD/SUB/MUL/SHL).

**Tried.**  All judged "same": attacked, not guarded.
- 4: b.c, j.c: `(uint32_t)(x >> n)` of a known 64-bit value, direct and through static inline.
- 5: b.c, e.c, i.c: 64-bit mixes with signed and unsigned 32-bit and narrow operands.
- 6: a.c, d.c, h.c, j.c: narrow results that overflow, then shifted, compared, widened.
- 8: c.c: union of float and unsigned (one case only).

**Open.**  No program shows the IR shape that 4, 5 or 6 would need (an op whose source is wider than its dest, or a narrow TEMP read as int): the tree's armv8m-tcc was a native ARM build, so no IR was dumped. Line coverage does not say which ops or widths reached the fold. irop_get_imm64_ex on an unsigned 32-bit immediate was not read. The callers' LOAD/ASSIGN rewrite suppression was not reviewed.

## `kb_dest_narrow_wide_src`

- hash: ee56f4c492
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** For a non-INT64 integer dest with an INT64/FP source, replaces the first INT64 TEMP operand whose low 32 bits are fully known with that INT32 immediate (listed ops only) and returns 0 to go on to the scalar path; otherwise, or if a wide operand remains, it drops the dest's facts and returns 1.

**Needs.**
1. The TEMP's fact is current and describes the low 32 bits of a 64-bit value.
2. All 32 low bits are known.
3. The operand is the TEMP's value, not a dereference or address form of it.
4. The result depends only on the low 32 bits of the replaced operand. This fails for src1 of SHR/SAR (the high half moves down); for a shift count it holds in any defined program.
5. The dest is at most 32 bits and integer.
6. An immediate may be put in this slot: no barrel-shift annotation on src2.
7. If a wide operand remains, the half-rewritten instruction still means the same, and the dest keeps no fact.
8. The is_low32 facts themselves are right (kb_dest_track_wide_dest), and no later definition of the TEMP leaves is_low32 stale.

**Checked by.**
1. Line 1165 (gen and is_low32).
2. Line 1166.
3. NOTHING (no is_lval test at 1156-1166; I infer a 32-bit pointer TEMP never gets is_low32, which only INT64 dests set).
4. NOTHING (line 1147 admits SHR and SAR for either side).
5. Line 1150 excludes INT64; `known_bits.c: kb_handle_dest` (1454-1458) excludes FP and STRUCT.
6. NOTHING in this function (tcc_ir_set_src2 aborts only under CONFIG_TCC_DEBUG; pass order not checked).
7. Lines 1188-1191 drop the fact; the meaning of the mixed-width instruction: NOTHING (only one operand was changed).
8. Partly: lines 1223, 1306, 1343 clear is_low32; the other sites that set gen (934, 948, 970, 1032, 1386, 1393) do not.

**Tried.**
- 3: no program written for a dereference operand; not attacked.
- 4: `(u32)(t >> 32)`, `>> 4`, `>> 31`, `(>> 8) >> 24`, `/ 2^32`, signed `>> 32`, shift in a loop, through static inline helpers (a.c, d.c, e.c, f.c): same. In the d.c IR the shift keeps its own temp and a separate ASSIGN truncates; I infer the shift is 64-bit, so the dest is wide and this function is not reached for it.
- 6: not attacked.
- 7: `b - t`, `t & b`, `b << t`, compound assignments to a 32-bit variable (b.c, e.c, f.c): same, but lines 1190-1191 never ran.
- 8: truncation to char/short, ADD/SUB chains, `| 5`, unions (c.c, e.c): same.

**Open.**
- Weak. The narrowing ran (45 of 48 lines in d.c, e.c, f.c), but line 1177 (src2 replaced) and 1190-1191 (still wide) never did. The IR looked at (d.c only) showed the rewrite on ASSIGN.
- Condition 4 is a latent defect if any pass produces SHR/SAR with an INT64 src1 and a 32-bit dest before a known_bits run. I did not find such a producer; the search was only a grep for "narrow" comments. Dropping SHR/SAR for side 1 would close it.
- IR dumps do not print operand widths, so the shift widths above are inferred.
- b.c needed its shift counts made defined; the corrected version reached no narrowing (27 of 48 lines).

## `kb_dest_try_const_fold`

- hash: 1cf93c9c6c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** When every source of a TMP-defining op is a known constant and `kb_const_compute` supports the op, it records the result as the TMP's constant, rewrites the op to `ASSIGN #imm` (except ASSIGN, non-LOAD ops with an lval source, and some narrow LOADs) and returns 1.

**Needs.**
1. The dest is a TMP value, not a memory write.
2. An immediate source is an integer value, not a symbol, float pool index or aggregate.
3. A memory source is not volatile.
4. A memory source's stack-slot fact is what memory holds on every path here (stores, calls, asm, aliases, joins).
5. A narrow or partially overwritten slot is never read as a fully known word.
6. A narrow source is extended by its own width and signedness; a 64-bit source has both halves.
7. A TMP source's constant belongs to the current definition.
8. The computed result equals the op's result at the dest width (32/64, shift counts, ZEXT source width).
9. A narrow (INT8/INT16) dest's recorded constant and immediate are truncated/extended before any wider use.
10. A 64-bit immediate held as IMM32 is sign-extended into both halves, whatever `is_unsigned` says.
11. The replaced instruction has no effect besides its dest.
12. Facts left in `tmp_kb[dpos]` from an earlier definition (stack_off, is_low32) do not contradict the new one.

**Checked by.**
1. known_bits.c: kb_handle_dest, line 1432.
2. 402, 408-410.
3. 427.
4. known_bits.c: kb_store, kb_store_indexed, kb_call, kb_barrier, kb_each_pre. Incomplete: see the four open known-bits reports.
5. 354; known_bits.c: kb_apply_store_width, kb_invalidate_overlapping_slots.
6. 433-441, 450, 465.
7. 461; kb_handle_dest line 1441; kb_each_pre (gen bump).
8. 484-533; const_eval.c: ir_opt_const_binop (shift range).
9. NOTHING here (531-533 only normalise to 32 bits). A later read through `kb_operand_const_u64` re-extends (465); `kb_operand` returns raw kz/ko.
10. 474-475 chooses IMM32 only if the value survives sign extension; codegen was seen to sign-extend for `#-16` (a.c `h`).
11. Op list at 487-528 (value ops and LOAD only); 427 for volatile reads.
12. kb_handle_dest line 1440 (stack_off). is_low32 is not written at 1032-1036, but kz/ko hold the new constant, so a stale 1 stays true.

**Tried.** 8 programs (out/a.c - out/h.c), all judged `same`; 14 to 43 of 44 lines per program. Line 1017 never ran.
- 9: byte/short slot reads, narrow increments and conversions, _Bool, bitfields (b.c, e.c, f.c, h.c): same. Attacked, not guarded. No IR was confirmed to define an INT8/INT16 TMP through ADD and read it at 32 bits.
- 10: 64-bit constants built from two int slots, add/mul/shift/xor (a.c): same.
- 4/5 (side checks): float/double/short/memset overwrite, variable index, struct return (c.c, e.c): same; c.c barely reached the function (14 lines).

**Open.**
- Line 1017 (narrow LOAD whose low bits are all ones) was not reached, so why that rewrite is suppressed, and whether the recorded constant is then safe, is untested.
- Condition 4 belongs to other functions and was only lightly attacked; the open reports were not reproduced.
- LOAD_POSTINC base update versus a TMP's `has_stack_off`, and an `is_llocal` STACKOFF with no vreg (would pass `kb_is_direct_stackoff`), were not examined.

## `kb_cmp_sign_branch_taken`

- hash: 37e6f27303
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a signed `CMP x,#0` + JUMPIF `tok`, returns 1/0/-1 (always/never/unknown) from x's known sign bit and "some known-1 bit".

**Needs.**
1. sign_one means bit 31 is known 1 (x < 0); sign_zero means bit 31 known 0 (x >= 0).
2. `nonzero` (ko != 0) with sign_zero implies x > 0: only valid if ko describes the same 32-bit value (int32 compare).
3. tok numbers: 0x9c LT, 0x9d GE, 0x9e LE, 0x9f GT, 0x94 EQ, 0x95 NE; unsigned/other tokens must give -1.
4. The CMP is against 0, is INT32, and the JUMPIF is the sole consumer of the flags.

**Checked by.**
1. Caller kb_cmp_fold_sign_branch line 1785 passes (ko>>31)&1, (kz>>31)&1.
2. Line 1786 passes ko != 0 and the caller line 1769 requires INT32 operands, so ko is the whole value; a known-1 bit besides a known-0 sign bit gives x >= 1. Line 1746.
3. Lines 1741-1757 return the right answer for every signed token and EQ/NE; unsigned tokens fall through to -1. I checked each case by hand: sign_one: LT,LE=1; GE,GT=0; EQ=0; NE=1. positive nonzero: LT,LE=0; GE,GT=1; EQ=0; NE=1. sign_zero only: LT=0, GE=1, the rest -1.
4. Line 1769-1771 (imm 0, INT32) and 1779 (next non-nop is a JUMPIF, not a jump target). Whether a later instruction reads the CMP flags (its NOP) is the caller's, not decided here.

**Tried.**  Nothing is NOTHING. Programs out/a.c, out/b.c (all six comparisons on values with known sign) were judged `same` but the judge says this function did not run (another pass folds first), so no dynamic evidence.
- (verifier) out/v1.c: the comparison written directly on a temp (`((x & 0x7fffffff) | 1) > 0`, and `<= 0` on a forwarded local in the memory group): same, 5 of 15 lines ran (the sign_zero && nonzero arm, 1745-1749); the CMP+JUMPIF was folded by known_bits. The sign_one arm (1741-1744, `(x | 0x80000000) < 0`) and the sign_zero-only arm did not run.

**Open.**  Both sign_one and sign_zero set (contradictory bits): sign_one wins, harmless since the path is then unreachable. Dynamic reach: only the positive-nonzero arm (out/v1.c); `x | 0x80000000` did not give a known-1 sign bit at this CMP, so the sign_one arm is unproven.

## `tcc_ir_opt_known_bits_ex`

- hash: f7fcbdc68d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Runs the known_bits generators through the stateful runner and returns the change count.

**Needs.**
1. none beyond the types (a forwarder; correctness lives in the generators and runner).

**Checked by.**
1. n/a.

**Tried.**  Ran by out/a.c, out/b.c, out/v1.c: same.

**Open.**  nothing.

## `tcc_ir_opt_known_bits__run`

- hash: 41ca6e9628
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Makes a fresh IROptCtx, runs the ex pass, frees the ctx, returns changes.

**Needs.**
1. none beyond the types (ctx_init/ctx_free pair, ctx freed on the only path).

**Checked by.**
1. Lines 1922-1925 pair init and free.

**Tried.**  (verifier) out/v1.c ran it (kb_cascade in the memory group): same, 5 of 5 lines.

**Open.**  nothing.

## `tcc_ir_opt_known_bits`

- hash: 68c5830ada
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Runs the pass unless TCC_DISABLE_PASS names it, timed, and returns the change count.

**Needs.**
1. none beyond the types.

**Checked by.**
1. n/a.

**Tried.**  (verifier) out/v1.c ran it (from kb_cascade): same, 4 of 4 lines.

**Open.**  nothing.

## `kb_operand`

- hash: 28c0ec265b
- status: draft
- report: known-bits-asm-address-escape.md, known-bits-call-ignores-indexed-stack-address.md, known-bits-escape-later-in-loop-ignored-by-call.md, known-bits-ignores-computed-goto-label.md, known-bits-stale-var-addr-after-memory-write.md, known-bits-var-address-lost-over-call.md, lbuild-signed-low-word-sign-extended-by-folders.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the known-zero/known-one masks of an operand: a volatile or unknown operand gives none, a direct stack-slot lval or a temp-derived stack lval gives the slot's tracked bits, a 32-bit immediate gives all 32 bits, a TEMP gives its tmp_kb entry of the current generation.

**Needs.**
1. A volatile read yields nothing.
2. A slot's bits are valid only if nothing wrote the slot since the entry was recorded (generation, calls, escapes, aliasing stores, other paths into the point).
3. The slot's bits describe the width the operand reads: a narrow (8/16-bit) read of a wider slot, or the reverse, must not get the full 32-bit mask unchanged.
4. A 64-bit/float operand gets nothing (halves/encoding).
5. An immediate's mask is the value at the operand's width and signedness (sign/zero-extended correctly).
6. A VAR/TEMP with STACKOFF home read as its own value is not treated as a dereference of a slot.
7. A TEMP's entry is current: same generation, position within max_tmp_pos.
8. The derived-address route (tmp has_stack_off / var_addr) is still valid: the address holder was not overwritten or changed by ADD/SUB.

**Checked by.**
1. line 588 (func_has_volatile_access && operand mark).
2. NOTHING in this function: stack_kb_lookup compares only gen and off (333-346); invalidation is the callers' business (open reports).
3. NOTHING here: the caller applies kb_apply_load_width only for LOAD (1253-1254); AND/OR/XOR/ADD/SUB (1259, 1314) use the mask unchanged. Callers may rely on the slot store having been width-normalised.
4. lines 596-597 (slot), 607-608 (immediate); a 64-bit TEMP is not excluded here (636-641) but the caller's scalar path is for <=32-bit dests.
5. line 604-614 (irop_get_imm64_ex, not read).
6. line 179 in kb_lval_stack_off, and line 160 (vreg < 0) in kb_is_direct_stackoff.
7. lines 635-637.
8. NOTHING here: vreg_addr_lookup (122-155) checks gen/has_stack_off only; see known-bits-stale-var-addr-after-memory-write.md and known-bits-var-address-lost-over-call.md.

**Tried.**
- 3: unions/int arrays read through signed/unsigned char and short pointers after a wider store, masks/compares/ORs/XORs on the narrow value (a1, b1, c1, c2): same, 596-600 ran in b1, c1, c2, d1.
- 3: struct with mixed-width fields, sub-word stores into a wider slot (a2, b2): same, but the direct-stack path (596-600) did not run in a1/a2/b2 (locals became vregs).
- 1: volatile array in a loop (d1): same; line 589 ran only there.
- 4: long long array and float punned to unsigned (d1): same.
- 2: slot modified in loop and in a conditional (d1 f4, f5): same.
- 5: signed/unsigned char and short constants widened (a3): same.

**Open.**  Lines 625 (lval through tmp stack address) and 636-638 (TEMP of wrong gen / out of range) were rarely or never reached by my programs (609 never: 64-bit/float immediate). Conditions 2 and 8 are attacked by the known reports, not guarded here. No new bug found; weak: the temp-derived and cross-generation paths hardly ran.

## `kb_operand_const_u64`

- hash: d5549dea21
- status: draft
- report: lbuild-signed-low-word-sign-extended-by-folders.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 and a 64-bit value in *out when the operand is a known constant: a plain immediate (read raw, sign-extended from imm32), a non-volatile lval on a tracked stack slot whose 32 bits are fully known (extended by btype/is_unsigned, INT64 from two slots), or a TEMP with a recorded constant (extended by btype/is_unsigned). Returns 0 otherwise.

**Needs.**
1. An immediate's 64-bit value equals the value the operand has in its own type (a 32-bit unsigned immediate >= 2^31 is stored in imm32 and sign-extended, so the callers must narrow it to the width they use).
2. FLOAT/STRUCT immediates and lvals are refused (pool index, no scalar form).
3. A volatile access is never treated as constant.
4. The lval's slot offset is the slot actually read (direct STACKOFF, or a VAR/TEMP that currently holds that address; a vreg's own value is not a dereference).
5. The slot's known bits are valid now (generation) and cover every byte read: both 32-bit halves for INT64, all 32 bits for narrower loads.
6. A narrow load is extended by its own signedness (INT8/INT16/INT32 with is_unsigned from the operand).
7. A TEMP constant is valid only for the current generation and is re-extended at the width of the use, not of the definition.
8. BOOL and the default btype are returned unmasked (the stored value must already be 0/1).
9. The slot offset +4 for the high half is the high half (little endian) and cannot be a partial or overlapping slot.

**Checked by.**
1. NOTHING in this function: line 417 reads raw; ZEXT at 495 and kb_const_compute narrow it. Not verified for every caller.
2. 408-410 (immediates), 443-445 and 453 (lvals).
3. 427.
4. 168-172, 179-180 (kb_lval_stack_off), 135-139 and 146-150 (vreg_addr_lookup).
5. 354 (stack_kb_const32: all 32 bits known), 338 (gen). Whether a sub-word store sets all 32 bits is decided by the slot writer, not here.
6. 450 and 465 via kb_apply_const_width (371, 376, 381).
7. 461.
8. NOTHING.
9. NOTHING (offsets come from the slot table; overlap handling is in the writer, not here).

**Tried.**
- 1: uint32 0xF0000000/0x80000001 widened to u64 then shifted/divided/multiplied, signed/unsigned short/char/int mixes widened to 64-bit and compared (out/a1.c): same.
- 1, 6: arrays of 64-bit, u8/s8/u16/s16/u32/s32 with constant stores, widened and compared (out/b1.c): same.
- 5, 9: a byte/short/int store overwriting part of a constant slot, then wider load; memcpy of two u32 into u64 (out/c1.c, b1.c g5): same.
- 8: _Bool array elements and 255 in unsigned char (b1.c g4): same.
- 1, 5: scalar 64-bit locals with constant compare (out/d1.c): same.

**Open.**  Lines 410, 428, 433, 436-440 (INT64 slot read, never ran in any program), 443-444, 448-453 (narrow slot read ran only in the b1/c1 programs) were reached little or not at all: the INT64-lval and the TEMP-with-stored-width paths are effectively untested here, so this card is weak. Callers 994/998 (kb_const_compute) and the CMP fold at 1719 were not reviewed. No new bug found.

## `kb_compute`

- hash: 0aec28de17
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Given the known-zero/known-one masks of the operands of AND, OR, XOR, SHL, SHR, SAR (count fully known), ASSIGN, LOAD, ZEXT, ADD, SUB, it returns the masks of the 32-bit result and 1 if any bit is known.

**Needs.**
1. AND/OR/XOR transfer functions are sound for any consistent (kz & ko == 0) input; an operand with no knowledge is passed as 0/0.
2. SHL/SHR: count fully known and 0..31 (counts >= 32 never arrive); vacated bits are known zero.
3. SAR: vacated high bits take the sign bit's knowledge, and are unknown when the sign is unknown.
4. ASSIGN/LOAD/ZEXT: copying a's masks is right only if a's masks already describe the dest's width (no bits above the source width left claiming a wrong value; ZEXT must clear the bits above the source width).
5. ADD/SUB: the ripple stops at the first unknown bit/carry, SUB = a + ~b + 1 with the b masks swapped; everything above the stop is unknown.
6. The 32-bit result is valid for the dest's type: the caller truncates/extends to a narrow (INT8/INT16) or 64-bit dest.
7. The return value says "some bit known", not "all"; the caller checks for the full-constant case itself.

**Checked by.**
1. 654-665 (formulas); unknown operands zeroed in known_bits.c: kb_dest_scalar_compute (1266-1267 AND/OR/XOR, 1321-1322 ADD/SUB, 1352 shifts).
2. 668-669 (count must be known), 670 (&31), 678-680, 696-698; caller 1347 restricts amt to 0..31 and folds amt>=32 SHL/SHR itself (1331-1346).
3. 715-722.
4. NOTHING for ZEXT (729-730 copies a unchanged; width truncation only exists for LOAD, kb_apply_load_width, 1253-1254 in the caller).
5. 742-766.
6. NOTHING in this function (dest width is not a parameter); the caller's 1363-1387 builds an imm32 of dest_btype from dko (1376-1377) without truncation to the dest width.
7. 774 and caller 1366-1370.

**Tried.**
- 4: ZEXT/ASSIGN of a narrow value whose 32-bit kb exceeds the width (uchar x+100 casts, uchar <<4, short +1000, schar +100, via masked temps; out/a2.c, b1.c, b2.c, e1.c same, a1.c missed: no ADD/SUB/shift reached): the front end puts a width truncation in the IR before the kb sees it, and several programs did not reach ADD/SUB at all because VAR operands carry no kb (out/c1.c: missed the carry loop).
- 5: ADD/SUB with partially known low bits, carry out of the known region, SUB with constant lhs (out/d1.c): same, loop 741-772 ran.
- 3: SAR with known/unknown/zero sign (out/d2.c): same.
- 6: 64-bit low-word ADD/SUB chain (out/f1.c): same.

**Open.**  Weak: the narrow-dest condition 4/6 is attacked, not guarded, but the front end's casts hid it in every program. ZEXT from INT8/INT16 temps with unclean upper kb was not reached (needs an IR where ZEXT's src is a narrow temp that kb marks with high bits). SHL/SHR/SAR n==0 branches (673-674, 691-692, 709-710) never ran. Callers' 64-bit paths (1098) only partly reviewed.
