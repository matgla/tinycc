# lib/fp/soft/fdiv.c

## `__aeabi_fdiv`

- hash: 855ca503fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Soft-float IEEE single division a/b, round-to-nearest-even, with NaN/inf/zero special cases and gradual underflow.

**Needs.**
1. NaN operand gives a NaN; inf/inf and 0/0 give the default NaN.
2. x/inf gives signed 0, inf/x gives signed inf, x/0 gives signed inf, 0/x gives signed 0, and the sign is the XOR of the operand signs.
3. Subnormal operands are normalised, with the exponent adjusted to match, before the division.
4. The quotient has its leading bit at 23+SFP_GRS (bit 26), which is where the packer expects it.
5. A non-zero remainder is folded into the sticky bit, so ties and near-ties are told apart.
6. The packer rounds to nearest-even, handles underflow to subnormal with a sticky shift, carries up a binade, and overflows to inf.
7. No integer overflow or out-of-range shift in the 64-bit dividend, in the exponent range, or in the normalising loops.

**Checked by.**
1. 30-39 (NaN returns a NaN; inf/inf gives 0x7FC00000 at 46)
2. 49, 54, 66, 71, 27 (sign XOR)
3. 78-103 (the loops end because a non-zero mantissa is guaranteed once the zero checks at 59-73 have run)
4. 114-118 (alignment) with 124 (27 iterations)
5. 139
6. soft_common.h sfp_round_pack_float, via t1.c and t2.c
7. dividend < 2*divisor < 2^26, so it fits in 64 bits; the exponent is at least -22-254+127 and fits in int; a sticky shift of 32 or more is handled in sfp_shr_sticky32

**Tried.**
- out/t1.c: 20x20 special/edge operand pairs in all sign combinations, plus 6000 pseudo-random bit patterns, hashed. Verdict same, 62 of 62 lines.
- out/t2.c: 8000 cases of a divided by a power of two or a random normal/subnormal b, aimed at exact subnormal ties and sticky shifts. Verdict same, 46 of 62 lines. The unrun lines are the NaN/inf/zero returns.

**Open.**
- Hard-float builds (VFP vdiv) never call this function and were not tried.
- The NaN payload and sign were normalised in my programs: the hosts' payload rules are not the target.
- Not looked at: the float-abi soft pragma report. Not reviewed beyond a read: the other callers.
