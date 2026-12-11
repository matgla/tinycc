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
