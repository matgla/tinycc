# source/opt/ssa/scalar/strength.c

## `sr_imm_ok`

- hash: 2eae65bfce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 0 when either operand is 64-bit and the imm32 is negative as int32 (it would be sign-extended), else 1.

**Needs.**  1. A 64-bit operation reads its IMM32 sign-extended, so 0x80000000 is not 2^31.
2. Width is judged from imm or other.

**Checked by.**  1. line 31 refuses negative imm32 when wide.
2. line 30 looks at both btypes; the destination width is not looked at (callers: sr_mul passes val_op; sr_udiv/sr_umod pass src2 twice, so only src2's btype counts).

**Tried.**  Programs a1, a3: 64-bit and 32-bit x*, /, % by 0x80000000 reached via propagated constants (cast, unsigned/signed k): all agree with hosts.

**Open.**  A 64-bit udiv/umod whose divisor imm is typed INT32 while the dividend is INT64 was not constructed (frontend always widened the constant in the tries).

## `mul_pick_imm`

- hash: aa8bfd9766
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Picks the non-lval IMM32 operand of a MUL as imm, the other as val; src2 preferred.

**Needs.**  1. Operands commute (MUL is commutative).
2. is_imm32 gives a readable .u.imm32.

**Checked by.**  1. MUL is commutative.
2. ssa_opt_helpers.h: is_imm32.

**Tried.**  none needed: both imm: either choice is equal.

**Open.**  nothing

## `sr_mul`

- hash: 25548577f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites MUL by a positive power-of-two imm32 into SHL by the exponent.

**Needs.**  1. imm is a nonzero power of 2 at 32 bits.
2. The imm is not a sign-extended negative at 64 bits.
3. The result width is that of the op (SHL keeps dest).
4. val operand is placed in src1.

**Checked by.**  1. line 51 is_power_of_2_shift.
2. line 50 sr_imm_ok.
3. NOTHING (dest unchanged by REWRITE; not checked here).
4. line 52 set_src1_ref(val_op).

**Tried.**  3: a1/a3: u64*2^31, u32*2^31, imm in src1, (u64)u32*2^31 all agree. Note: the front end already turns x*8 into SHL, so the rule fires only for constants found later (a3).

**Open.**  A 32-bit imm typed INT32 on a mul whose dest is 64-bit was not produced.

## `sr_udiv`

- hash: 86271c1adc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites UDIV by a power-of-two imm32 into SHR.

**Needs.**  1. Divisor is non-lval imm32, power of two.
2. Not a sign-extended 64-bit negative.
3. Op is unsigned (UDIV).

**Checked by.**  1. line 60.
2. line 61 (btype of src2 only).
3. opcode match.

**Tried.**  2: a3 c, e (u64 / 2^31 by propagated constant) agree.

**Open.**  as for sr_imm_ok

## `sr_umod`

- hash: e18bcbc781
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites UMOD by a power-of-two imm32 into AND with imm-1.

**Needs.**  1. Divisor non-lval imm32, power of two.
2. Not a sign-extended 64-bit negative.
3. imm-1 fits the AND immediate at the op's width.

**Checked by.**  1. line 71/73.
2. line 72.
3. NOTHING (mask 2^k-1 is positive int32, fits).

**Tried.**  3: a1, a3 u64 % 2^30, 2^31, 2^32 agree.

**Open.**  nothing

## `ssa_opt_strength`

- hash: 3ebf5eadf8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the three strength generators over the function.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing
