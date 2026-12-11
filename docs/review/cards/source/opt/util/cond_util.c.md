# source/opt/util/cond_util.c

## `evaluate_compare_condition`

- hash: eeccdce4df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Evaluates a compare token on two int64 values as 64-bit (signed or unsigned per token); -1 for an unknown token.

**Needs.**
1. val1/val2 already sign/zero-extended to 64 bits the way the compare's width needs.
2. cond_token is one of the ten int tokens (hex literals match tcc.h TOK_*).
3. Caller treats -1 as 'do not fold'.

**Checked by.**
1. NOTHING here; the width-aware wrapper evaluate_compare_condition_cmp_operands (line 335-384) narrows 32-bit values. Direct callers (iv_strength_reduction.c, const_prop_tmp.c) pass 64-bit values themselves.
2. lines 20-39 hex values; default line 40-41 returns -1.
3. const_prop_tmp.c: `if (result < 0) return 0`.

**Tried.**  Programs a1,a2,b1,b2 (signed/unsigned, narrow, 64-bit constant compares) were judged same; the 64-bit signed/unsigned cases ran. No wrong fold seen.

**Open.**  Hex literals not re-checked against tcc.h by build; the iv_strength_reduction callers were not examined.

## `vrp_negate_cmp_tok`

- hash: 522785cc73
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Logical negation of a 32/64-bit int compare token (LT<->GE, ULE<->UGT, EQ<->NE), -1 otherwise.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `vrp_swap_cmp_tok`

- hash: 0ce4cca921
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand-swap mirror of a compare token (LT<->GT, EQ/NE fixed), -1 otherwise.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `vrp_cmp_implies`

- hash: 0dd94c9a01
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if `known_true` guarantees `check` (equal tokens, EQ=>LE/GE/ULE/UGE, strict=>non-strict or NE); else 0.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  out/c2.c (verification): `if (a < b) ..; if (a <= b)` and the swapped `b < a` (vrp redundant-compare fold): 6 of 16 lines ran, `same`.

**Open.**  nothing.

## `fcmp_cmp_implies`

- hash: dfc5f3e31d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Float implication table like vrp_cmp_implies; no caller outside its own file (dead code).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  Verification: no program can reach it -- it has no caller in the tree (declared in opt_utils.h; only the unit test tests/unit/arm/armv8m/test_opt_utils.c calls it).

**Open.**  Dead code in the compiler (unit-tested only), so nothing it decides reaches generated code.

## `swap_cond_token`

- hash: 16776abdfd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand-swap mirror of a token by hex literal, -1 otherwise; same table as vrp_swap_cmp_tok.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  out/c2.c (verification): `(unsigned long long)x > 4` / `<= 1000` (cmp_narrow_64 swaps the constant back) and an invariant counted loop: 6 of 22 lines ran, `same`.

**Open.**  nothing.

## `invert_cond_token`

- hash: ff889a5fa9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Logical negation of an int token by hex literal, -1 otherwise (not valid for float NaN compares).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `invert_condition`

- hash: 95e4b18249
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Logical negation of an int token, -1 otherwise; same table as vrp_negate_cmp_tok.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `ir_negate_condition`

- hash: e08e8dd330
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Flips bit 0 of the condition code (cond ^ 1); relies on the token numbering pairing each condition with its inverse.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `nan_compare_branch_result`

- hash: a8c7f89dac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Branch outcome for a compare with a NaN operand: 0 for EQ/LT/LE/ULT/ULE, 1 for NE, -1 (do not fold) otherwise.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  out/c1.c (verification): float/double compares of a NaN with a constant folded by const_prop_tmp: 6 of 8 lines ran, `same`.

**Open.**  nothing.

## `cmp_operand_is_unsigned_int`

- hash: 88f8362933
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the operand is flagged unsigned and has an integer btype (or I64 pool tag).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `cmp_operands_unsigned_width`

- hash: 79ccfe5d35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  64 if either operand's btype is INT64, else 32.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `unsigned_cond_for_cmp_operands`

- hash: 0373612ec5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns LT/GE/LE/GT into the unsigned token when either operand is flagged unsigned.

**Needs.**
1. An unsigned flag on one operand really means the C comparison is unsigned (usual arithmetic conversions), including a narrow unsigned operand against a signed int.
2. For a 64-bit compare, an unsigned 32-bit operand against a signed INT64 stays signed.

**Checked by.**
1. NOTHING in this function; the frontend inserts casts so a promoted uchar/ushort compare reaches the IR as int. a1 f1,f2,f6 and a2 g2,g5 (uchar vs negative int) behaved right at all levels.
2. NOTHING; a1 f4,f5 and b2 k1,k3 (long long vs unsigned int) behaved right.

**Tried.**  a1/a2/b1/b2 judged same; the lines 284-295 switch ran in b2 k3/a2 g3-g4.

**Open.**  A pass that retypes an operand after the frontend cast (fused loads, copy propagation of an unsigned-flagged vreg into a signed compare) was not hunted.

## `evaluate_compare_condition_cmp_annotated`

- hash: 4bc1602877
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies a barrel-shift annotation on the CMP to val2, then evaluates the compare; -1 for 64-bit operands or an unknown shift type.

**Needs.**
1. Shift amounts: LSR/ASR/ROR by 0 and LSL by 0 behave as in hardware (amount 0 in LSR/ASR encodes 32 on ARM).
2. val2 holds the value that the shift was fused onto, 32 bits.
3. Callers have the CMP quad.

**Checked by.**
1. lines 318-325: amount 0 is identity for LSL/LSR/ASR/ROR; the ARM immediate encoding LSR #32 / ASR #32 is not representable in bs&31 so is presumably not produced; NOTHING verifies that.
2. lines 313-314 refuse 64-bit.
3. caller loop_rotate.c:158,166 and seq_guard_elim.c pass the quad.

**Tried.**  b1 h5 (shifted compares) ran with the annotated path at most only partly (lines 313-326 did not run in any program); no program reached the shift code.

**Open.**  Shift code lines 313-326 never executed by my programs; the fused-barrel compare shape was not produced.

## `evaluate_compare_condition_cmp_operands`

- hash: 53f2ed26ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Evaluates a compare on two constants honouring the operand widths and unsigned flags: 32-bit compares on the low words, 64-bit when either btype is INT64.

**Needs.**
1. val1/val2 low 32 bits are the value for a 32-bit compare (upper bits ignored: lines 337-338, 342, 366-367).
2. For a 64-bit compare both values are properly extended; a 32-bit operand paired with an INT64 one must be extended by its own signedness.
3. Signed vs unsigned token decided by unsigned_cond_for_cmp_operands.
4. The switch fallthrough at line 381 (inner default: break) goes to default line 383 and evaluates as 64-bit; unreachable for the four U tokens.

**Checked by.**
1. lines 337-338, 342-346, 366-367.
2. NOTHING here; relies on caller extension. Pool I64 tag for a 32-bit constant may be zero-extended (comment 269-272) - for a mixed INT64/INT32 compare, the 32-bit side would be taken zero-extended.
3. line 334.
4. all four U cases return inside the inner switch; line 382 default unreachable for those.

**Tried.**  b1 h3,h4 and b2 k1,k2 (64-bit compares with constants above/below 32 bits, mixed sign) were same. Did not produce a mixed INT32 unsigned constant against INT64 vreg with known value above 0x7fffffff beyond a1 f4/f5 (same).

**Open.**  Mixed-width case with a zero-extended I64-pool 32-bit constant of a signed type (negative) not constructed.
