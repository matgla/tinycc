# lib/fp/soft/dmul.c

## `__aeabi_dmul`

- hash: 4aedd8d37d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns the IEEE 754 binary64 product of `a` and `b`, rounded to nearest-even.

**Needs.**
1. A NaN operand gives a quiet NaN.
2. inf * 0 and 0 * inf give NaN; other infinity and zero cases give inf or zero with the XOR of the signs.
3. The power-of-two shortcut is taken only when both operands are normal and the result exponent is in 1..0x7FE.
4. The subnormal normalisation loops get a nonzero mantissa, so they end.
5. The 128-bit product is exact, with no lost carry.
6. The leading bit of the product is at 104 or 105, and the shift and exponent follow it.
7. Guard and sticky cover every bit below the kept significand.
8. Underflow is rounded once, at subnormal precision; a shift of 64 or more stays defined.
9. Overflow, including by rounding carry, gives infinity before the exponent is masked.

**Checked by.**
1. NOTHING for signaling NaNs (85, 91, 106 copy the operand); C23 Annex F (F.2.1) does not define signaling NaNs, so this is not a C miscompile (dmul-snan-returned-unquieted.md rejected at verification). Quiet NaNs: 83, 89, 104.
2. 94, 99, 110, 115, 121, 123
3. 132, 142
4. 121 (zeros have returned; 81 and 102 exclude exponent 0x7FF)
5. 40, 42, 45
6. 164-189, 211-215
7. 234-239, 244-249, 263
8. 264 (`soft_common.h: sfp_round_pack_double`, `sfp_shr_sticky64`)
9. `soft_common.h: sfp_round_pack_double` (`exp >= 0x7FF`)

**Tried.**
- 1: `out/snan.c`: o0 (signaling NaN returned as is); not a bug in C terms, see Checked by 1.
- Conditions 2-9, `out/edges.c` (cross product of 25 exponents and 11 mantissas for each operand): same, 79 of 79 lines ran.
- Conditions 3-9, `out/random.c` (random, near-limit, sparse-mantissa and subnormal operands): same, 60 of 79 lines ran.

**Open.**  NaN payload and sign were canonicalised in edges.c and random.c, so which NaN is chosen was checked only by
snan.c. The sign of the default NaN (lines 96, 112) differs from x86 and was not counted. Other rounding modes and
exception flags are not implemented here and were not examined. The vectors are samples, not a proof. Coverage is
measured on a gcc -O0 build of dmul.c; results come from the tcc-built runtime.
