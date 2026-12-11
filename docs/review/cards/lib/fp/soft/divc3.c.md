# lib/fp/soft/divc3.c

## `fabs_f`

- hash: 088db39d24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns |value| by negating when value < 0; -0.0 and NaN are returned unchanged (so fabs(-0.0) is -0.0, not +0.0).

**Needs.**  1. Only the magnitude in comparisons matters to callers (-0.0 compares equal to 0.0, NaN compares false either way).

**Checked by.**  1. Callers in __divsc3/__divdc3 only use the result in <, >, >= tests, where the sign of zero is irrelevant: NOTHING needed for the callers; the deviation from C fabs on -0.0 is not observable there.

**Tried.**  p1.c: complex division with zeros, infinities, NaNs, at all levels: same, 2 of 2 lines ran.

**Open.**  nothing

## `isnan_f`

- hash: 6128e061b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff value is NaN, via value != value.

**Needs.**  1. The compiler must not fold x != x to 0 (no -ffast-math semantics) and must implement NaN-unordered compare.

**Checked by.**  1. Compare codegen at each level (p1.c: NaN inputs gave NaN results, matching the hosts).

**Tried.**  p1.c: same.

**Open.**  nothing

## `isinf_f`

- hash: 6c3b1616d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff the bit pattern is +/-infinity.

**Needs.**  1. float_bits/double_bits union has the same size as the float/double with .bits unsigned of matching width.

**Checked by.**  1. float_bits/double_bits typedefs in the file (not shown in this group); p1.c matched the hosts.

**Tried.**  p1.c: infinite operands of both signs, same.

**Open.**  nothing

## `isfinite_f`

- hash: c25757244f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff the exponent field is not all ones (not inf, not NaN).

**Needs.**  1. Same union layout as isinf.

**Checked by.**  1. Union typedefs; p1.c matched the hosts.

**Tried.**  p1.c: same.

**Open.**  nothing

## `copysign_f`

- hash: 86721f7c41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns magnitude's magnitude with sign's sign bit, by bit operations on the unions.

**Needs.**  1. Union layout as above; the sign bit mask is the top bit of .bits.

**Checked by.**  1. Masks 0x7fffffff / 0x80000000 (or the 64-bit ones) at lines 113 and 274.

**Tried.**  p1.c: signed zero and signed infinity divisors (-0, -inf) gave the host's signs, same.

**Open.**  nothing

## `fabs_d`

- hash: 2ade627959
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns |value| by negating when value < 0; -0.0 and NaN are returned unchanged (so fabs(-0.0) is -0.0, not +0.0).

**Needs.**  1. Only the magnitude in comparisons matters to callers (-0.0 compares equal to 0.0, NaN compares false either way).

**Checked by.**  1. Callers in __divsc3/__divdc3 only use the result in <, >, >= tests, where the sign of zero is irrelevant: NOTHING needed for the callers; the deviation from C fabs on -0.0 is not observable there.

**Tried.**  p1.c: complex division with zeros, infinities, NaNs, at all levels: same, 2 of 2 lines ran.

**Open.**  nothing

## `isnan_d`

- hash: 90f83fe4cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff value is NaN, via value != value.

**Needs.**  1. The compiler must not fold x != x to 0 (no -ffast-math semantics) and must implement NaN-unordered compare.

**Checked by.**  1. Compare codegen at each level (p1.c: NaN inputs gave NaN results, matching the hosts).

**Tried.**  p1.c: same.

**Open.**  nothing

## `isinf_d`

- hash: 7b8e30b345
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff the bit pattern is +/-infinity.

**Needs.**  1. float_bits/double_bits union has the same size as the float/double with .bits unsigned of matching width.

**Checked by.**  1. float_bits/double_bits typedefs in the file (not shown in this group); p1.c matched the hosts.

**Tried.**  p1.c: infinite operands of both signs, same.

**Open.**  nothing

## `isfinite_d`

- hash: cd4eae4cc1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 iff the exponent field is not all ones (not inf, not NaN).

**Needs.**  1. Same union layout as isinf.

**Checked by.**  1. Union typedefs; p1.c matched the hosts.

**Tried.**  p1.c: same.

**Open.**  nothing

## `copysign_d`

- hash: 13e72e4d07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns magnitude's magnitude with sign's sign bit, by bit operations on the unions.

**Needs.**  1. Union layout as above; the sign bit mask is the top bit of .bits.

**Checked by.**  1. Masks 0x7fffffff / 0x80000000 (or the 64-bit ones) at lines 113 and 274.

**Tried.**  p1.c: signed zero and signed infinity divisors (-0, -inf) gave the host's signs, same.

**Open.**  nothing

## `__divdc3`

- hash: c8d367d8c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns (a+bi)/(c+di) for doubles by Smith's method with libgcc2-style range scaling, then repairs NaN+iNaN results into the C11 Annex G infinities and zeros.

**Needs.**
1. Pick the branch by |c| < |d| so |ratio| <= 1.
2. Scale by 1/2 when the larger divisor part is >= RBIG, so denom cannot overflow.
3. Scale by 1/eps when the divisor is tiny, or when a or b is tiny and the others are small, so ratio and denom do not underflow.
4. When ratio is subnormal or zero (|ratio| <= DBL_MIN), divide before multiplying.
5. The scaling changes all four parts equally, so the quotient is unchanged.
6. Recovery: c = d = 0 with a non-NaN part gives signed infinities. Finite c, d with infinite a or b gives the infinities. Infinite c or d with finite a, b gives zeros.
7. Helpers: fabs, isnan, isinf, isfinite and copysign must be exact on bit patterns, signed zero and NaN included.
8. The result is returned through the union with real/imag in the right order.
9. The double arithmetic itself (soft-float library) is correct.

**Checked by.**
1. 290 (the else branch handles |c| >= |d|, and NaN falls to else).
2. 292, 329.
3. 299, 306-307, 336, 343-344.
4. 316, 353.
5. 294-297, 301-304, 309-312 and the mirrored lines: all four parts are scaled together.
6. 365-385.
7. 243, 248, 256, 264, 274: bit tests and masks, checked by reading and by the sweeps.
8. 388-390 (one union).
9. NOTHING of its own: the soft-float library is only exercised through this function, and the sweeps agree with the hosts.

**Tried.**
- out/t1.c: all 8^4 combinations of 0, -0, 1, -2.5, 3e307, 1e-308, inf, nan. All 69 lines ran. Same as the hosts.
- out/t2.c, out/t4.c: extremes (DBL_MAX, DBL_MIN, denormal, 1e±300, eps). Same, 56 and 63 of 69 lines.
- out/t3.c: infinities of both signs, subnormals and 1.7e308. All 69 lines ran. Same.
- out/t5.c, out/t6.c: ±1.5·2^e for 12 exponents from -1074 to 1023 (t5), then shifted to sit on the thresholds (t6), all 12^4 combinations. Same, 56 and 48 of 69 lines.
- Output compared bit for bit, NaNs only by class.

**Open.**
- Lines 367-384 (NaN recovery) did not run in t2, t5 and t6. t1 and t3 covered them with all values at once, so the recovery arms were hit but not with many sign or magnitude variants.
- Not tried: the float-abi hard call path, and the callers' argument passing (arm-thumb-fp.c, outside this function).
- Weak finding: no bug found, and the function is a close copy of libgcc2.

## `__divsc3`

- hash: 01e792ff8c
- status: draft
- report: divsc3-scaling-overflow-nan.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the float complex quotient (a+bi)/(c+di) by Smith's algorithm with libgcc-style range scaling and the Annex G NaN recovery.

**Needs.**
1. Scaling by 2^23 (and halving) must not overflow or underflow a finite operand into inf/0.
2. Intermediate x, y are finite whenever the quotient is finite (ratio, denom, a*ratio+b stay in range).
3. The reassociated branch (|ratio| <= FLT_MIN) must not form 0*inf.
4. NaN recovery fires whenever a finite/infinite/zero case gives NaN, not only when both parts are NaN.
5. Branch choice |c|<|d| picks the larger denominator part; ratio |.| <= 1.
6. Halving when |c| or |d| >= FLT_MAX/2 keeps the quotient (ratio unchanged).
7. Signs of zero and infinity are those of the exact quotient.
8. Result goes through the union with real at offset 0, imag at 4.

**Checked by.**
1. NOTHING (lines 142-145, 179-182, 150-153, 187-190 multiply without a range test)
2. NOTHING (159-160, 196-197 overflow for FLT_MAX operands)
3. NOTHING (201-202 and 164-165: d*(b/c) with d == 0 and b/c = inf)
4. 206 tests isnan(x) && isnan(y) only: NOTHING for (inf, NaN) or (NaN, inf)
5. line 129 (fabs_f(c) < fabs_f(d)), else branch 168
6. lines 133-139, 170-176
7. NOTHING (several sign-of-zero differences from the hosts; likely algorithm differences, not chased)
8. lines 127-131 / 229-231 (judge ran them, outputs match on ordinary cases)

**Tried.**
- 1,2: out/b1.c (FLT_MAX,FLT_MAX)/(1,1) -> inf instead of FLT_MAX: o0 hit, see divsc3-scaling-overflow-nan.md.
- 1,4: out/b1.c (FLT_MAX,FLT_MAX)/(FLT_MIN,FLT_MIN) -> (inf, NaN): same report.
- 3: out/b1.c (0,1)/(0x1p-140,0) -> (NaN, inf): same report.
- out/t1..t4.c (judge: o0): ~7000 combinations of 0, inf, NaN, FLT_MAX, FLT_MIN, subnormals, powers of two. Their inf/NaN lines are the three causes of divsc3-scaling-overflow-nan.md (verified); the rest are 1-ulp and zero-sign differences of Smith's algorithm itself (the same divc3.c built with gcc gives the same bits; the hosts are correctly rounded), not a defect.
- 5,6: the large/small ordinary cases in t2/t4 agree up to 1 ulp.

**Open.**  Signed-zero differences and 1-ulp differences against the hosts were not classified (hosts use a different algorithm). The hard-float path (libgcc) and __divdc3 not reviewed. Only one program is a minimal repro (b1.c); t3/t4 diffs not individually reduced.
