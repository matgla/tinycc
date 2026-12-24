# lib/fp/soft/ddiv.c

## `__aeabi_ddiv`

- hash: 4ff76a6762
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a/b as an IEEE double, round-to-nearest-even, in software: specials first, subnormals normalized, quotient by two Knuth-D digit steps, then sfp_round_pack_double.

**Needs.**
1. NaN operand gives a NaN (a first, then b); inf/inf and 0/0 give NaN; inf/x, x/0 give inf; x/inf, 0/x give 0; the sign is a_sign^b_sign.
2. Subnormal operands are normalized with the exponent adjusted by the shift.
3. Both significands have bit 52 set on entry to the division (divisor in [2^52,2^53)).
4. After the one-bit alignment, dividend is in [divisor, 2*divisor), so the quotient has its leading bit at 55 (= 52+SFP_GRS).
5. sfp_div_sig64 returns floor(dividend*2^55/divisor) with a sticky bit for a non-zero remainder (digit steps, clamp, 2-overshoot correction, add-back).
6. result_exp (int) cannot overflow and goes to the packer unclamped.
7. Packer: subnormal results are shifted with sticky once, then rounded (no double rounding); round-up carry into the next binade; overflow to inf.

**Checked by.**
1. ddiv.c 180-210, 220-226, 244 (sign line 169).
2. ddiv.c 216-234, 240-253.
3. ddiv.c 228-233/237 and 247-252/256 (a zero mantissa cannot reach the loops: 218, 242).
4. ddiv.c 270-274.
5. ddiv.c 132-145 and the SFP_DIVSTEP macro: only the tests below; no proof.
6. NOTHING (|a_exp-b_exp| < ~2100, far from int range; reasoning only).
7. soft_common.h sfp_round_pack_double (lines 309-364): ran with subnormal and overflow results.

**Tried.**
- 5: out/r1,r3,r5,r6.c, out/st.c, st2.c: ~50k random and structured divisor/dividend pairs (all-ones, 2^k+-2, high-digit patterns, near-equal mantissas), exponent ranges full, near 1, subnormal, edges, compared with an independent bitwise integer long division and rounding model: no mismatch at -O0 and the other levels (hosts' x87 gcc rounds subnormal results twice, so there the model is the stated output).
- 1: out/sp.c: 15x15 table of specials (0, -0, inf, NaN, subnormal, max, 1, -1): same.
- 2/7: r1/r3 (subnormal operands and results): same.
- 3, 4: same program set.

**Open.**  The judge's line counts show 36/59 lines at most in the random programs and 59/59 in sp.c; the SFP_DIVSTEP clamp and add-back branches are inside a macro, so I cannot see whether they ran. Condition 6 only by reasoning. Which NaN payload is returned for a quiet/signalling NaN is not checked beyond "NaN" (the NaN input is returned unchanged by the code, not quieted).

## `sfp_divlu32`

- hash: e762dfc2c4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `floor(((uint64_t)u1 << 32 | u0) / v)` and stores the remainder in `*r`.

**Needs.**

1. `v >= 2^31` (normalized divisor so `vn1 >= 0x8000`, `q1 <= 2*b - 1`, and the add-back loop exits with `q1 < b`, `q0 < b`).
2. `u1 < v` (64-by-32 quotient fits in 32 bits and `un21 < v`).
3. `r != NULL` (valid out-pointer for the remainder).
4. Loop tests `q1 * vn0 > b * rhat + un1` and `q0 * vn0 > b * rhat + un0` do not overflow 32-bit `uint32_t`, and `un21` / `*r` unsigned subtraction wrap yields the exact non-negative remainder `< v`.

**Checked by.**

1. NOTHING in `sfp_divlu32`; guaranteed by `ddiv.c:134-135` (`sfp_div_sig64`: `d = divisor << 11`) together with `ddiv.c:216-238` (`__aeabi_ddiv`: normalizes `b_mant` to `[2^52, 2^53)` so `v1 >= 2^31`).
2. NOTHING in `sfp_divlu32`; guaranteed by `ddiv.c:76-88` (`SFP_DIVSTEP`: clamps `w2 >= v1` and only calls `sfp_divlu32` when `w2 < v1`).
3. NOTHING in `sfp_divlu32`; guaranteed by `ddiv.c:86` (`SFP_DIVSTEP`: passes `&r32_`).
4. `ddiv.c:41, 45-46, 54, 58-59` (`q1 >= b || ...` short-circuits when `q1 >= 65536`; `rhat >= b` breaks before `b * rhat` overflows; `0 <= true_rem < v < 2^32` fits in `uint32_t`).

**Tried.**

- `out/atk_ddiv.c`: exercised Knuth-D quotient overshoot (`q1 >= b`, `rhat >= b`), `v1 = 0x8000FFFF`, `v0 = 0xFFFFF800`, exact and near-exact divisions, subnormals, and halfway rounding ties through `__aeabi_ddiv` (`same`, `21 of 21 lines of sfp_divlu32 ran`).

**Open.**  Nothing.

## `sfp_div_sig64`

- hash: 802a7f0294
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `floor(dividend * 2^55 / divisor)` with `(remainder != 0)` ORed into bit 0 (`SFP_GRS = 3` sticky bit).

**Needs.**

1. `divisor` lies in `[2^52, 2^53)` (nonzero, implicit bit at bit 52, 11 leading zeros so `d = divisor << 11` has bit 63 set and loses no bits).
2. `dividend` lies in `[divisor, 2 * divisor)` (so `dividend < 2^54`, `w3 = (dividend << 2) >> 32 < 2^24 < v1`, and the 64-bit quotient fits in `[2^55, 2^56)`).
3. Each `SFP_DIVSTEP` handles the `w2 >= v1` clamp (`qh_ = 0xFFFFFFFFu`, 64-bit `rh_`), the second-digit estimate loop (`rh_ < 2^32` guard), and the Knuth-D `t2_ < 0` add-back without 64-bit overflow or borrow loss, leaving `w2 == 0` and `(w1:w0) < d`.
4. Any non-zero remainder after the second step sets bit 0 without altering an exact remainder.

**Checked by.**

1. NOTHING in `sfp_div_sig64`; guaranteed by `ddiv.c:216-238` (`__aeabi_ddiv`: returns on `b == 0`, shifts subnormals to `DOUBLE_IMPLICIT_BIT`, sets `DOUBLE_IMPLICIT_BIT` on normals).
2. NOTHING in `sfp_div_sig64`; guaranteed by `ddiv.c:240-257, 270-274` (`__aeabi_ddiv`: normalizes `a_mant` to `[2^52, 2^53)` and shifts `dividend <<= 1` when `dividend < divisor`).
3. `ddiv.c:75-119` (`SFP_DIVSTEP`: `rh_` is `uint64_t`, `while (rh_ < (1ULL << 32) && ...)` guards `rh_ << 32`, `t0_`/`t1_`/`t2_` are `int64_t`, `t2_ < 0` decrements `qh_` and adds `(v1:v0)` back).
4. `ddiv.c:144` (`(((uint64_t)q1 << 32) | q0) | ((w1 | w0) != 0)`).

**Tried.**

- `out/atk_ddiv.c`: tested `w2 == v1` clamp, `t2_ < 0` add-back, sticky=0 vs sticky=1 near halfway ties, subnormals, and gradual underflow (`same`, `9 of 9 lines of sfp_div_sig64 ran`).

**Open.**  Two extra x87-sensitive ties (`0x3FFFFFFFFFFFFFFFULL / 0x3FFFFFFFFFFFFFFEULL` and `0x000FFFFFFFFFFFFFULL / 0x3FEFFFFFFFFFFFFFULL`) were removed from `atk_ddiv.c` because the `gcc` host double-rounded via 80-bit x87 and disagreed with `clang`.
