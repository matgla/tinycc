# lib/fp/soft/fadd.c

## `__aeabi_fadd`

- hash: 9cc5b84ab9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the IEEE-754 binary32 sum of a and b (round-to-nearest-even, gradual underflow, NaN/Inf/zero-sign rules) computed on the bit patterns.

**Needs.**
1. NaN operand returns a NaN; Inf+(-Inf) returns NaN; otherwise Inf wins.
2. Zero signs: (-0)+(-0) = -0, other zero+zero = +0; zero + x = x; exact cancellation = +0.
3. Subnormal operands use effective exponent 1 and have no implicit bit.
4. Alignment never loses sticky information (shift >= 32 handled; shift count never UB).
5. The 3 guard bits suffice: mantissa sum < 2^28 cannot overflow uint32; subtraction with sticky stays correctly rounded.
6. a_mant >= b_mant choice gives the right result sign when exponents differ or are equal.
7. Normalisation, subnormal result, round-to-even, carry into next binade and overflow to Inf are right (sfp_round_pack_float).
8. Result is correct at every -O level of the compiled routine (union type-punning, inlined helpers).

**Checked by.**
1. fadd.c:28-54 (NaN and Inf tests; 0x7FC00000 at 44)
2. fadd.c:59-73, 134-137
3. fadd.c:78-85
4. soft_common.h sfp_shr_sticky32 226-230
5. fadd.c:89-90, 117, 122-131 (arithmetic: 24+3 bits, sum < 2^28)
6. fadd.c:122-131
7. soft_common.h sfp_round_pack_float (loops normalise, 1-exp shift, rem/lsb test, carry checks)
8. judge: t1,t2,t4 same (all levels agree with hosts)

**Tried.**
- t2.c: all 24x24 pairs of special values (zeros, subnormals, min/max normal, Inf, NaN, near-ties, 2^24 boundaries): same, 62/62 lines ran.
- t1.c / t4.c: 20000 / 200000 random pairs with exponents equal, adjacent, +-k, both subnormal, both near max (overflow), random sign (cancellation): same.
- t3.c: 1.0+small with exponent gaps 0..39 and mantissa patterns (ties, sticky), add and subtract, plus accumulation loops reaching overflow and subnormal range: same.

**Open.**
- Lines 30-31, 35-36, 42-48, 52-53, 61-62, 66-67, 71-72 did not run in t1/t3/t4 but did in t2 (all 62 lines).
- Hard-float ABI and the open pragma float-abi report not exercised. The accumulate test acc(0.1f,0.3f,100) made the hosts disagree among themselves (not tcc), so it was dropped; no tcc verdict on it.
- Only 6 judge runs / 5 programs used; call sites in arm-thumb-fp.c (complex add) not looked at.

## `__aeabi_fsub`

- hash: 2448a8c91a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes IEEE-754 binary32 `a - b` in round-to-nearest-even by flipping `b`'s sign bit and delegating to `__aeabi_fadd`.

**Needs.**

1. Flipping `b`'s sign bit and calling `__aeabi_fadd` agrees with IEEE-754 subtraction on `±0.0f` (`(-0) - (-0) = +0`, `(-0) - (+0) = -0`), `±inf`, exact cancellation (`x - x -> +0.0f`), subnormals, rounding ties, and overflow.
2. Any NaN input produces a NaN result (note: if `a` is non-NaN and `b` is NaN, flipping `b`'s sign bit changes the NaN sign bit, which IEEE 754 leaves unspecified for subtraction).

**Checked by.**

1. `fadd.c:153-154` (`ub.u ^= FLOAT_SIGN_BIT; return __aeabi_fadd(a, ub.f);`) together with `__aeabi_fadd` (`fadd.c:40-54, 59-73, 134-138`) and `sfp_round_pack_float` (`soft_common.h:253-305`).
2. `fadd.c:28-37` (`is_nan_f` returns `a_bits` or `b_bits`).

**Tried.**

- `out/atk_fsub.c`: tested all 4 signed-zero combinations, `±inf` combinations, subnormals and normal/subnormal boundary cancellation, halfway ties, large exponent differences, overflow, and NaN propagation (`same`, `4 of 4 lines of __aeabi_fsub ran`).

**Open.**  Nothing.
