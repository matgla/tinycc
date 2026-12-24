# lib/fp/soft/divc3.c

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

- hash: 3d4704926d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns (a+bi)/(c+di) for doubles by Smith's method with libgcc2-style range scaling, then repairs NaN results (one NaN part is enough) into the C11 Annex G infinities and zeros.  __divsc3 widens its float operands and calls this, so the float version never evaluates Smith's algorithm in float.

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

- hash: a992067c99
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the float complex quotient (a+bi)/(c+di) by widening the operands to double, calling __divdc3, and narrowing the result.  The float Smith implementation (scale-up by 2^23 for a tiny denominator, reassociated b/d or a/c, (b * ratio) + a for large a and b) overflowed float before the final division and turned finite quotients into inf or NaN; double's headroom over the whole float range keeps every intermediate finite whenever the quotient is.

**Needs.**
1. float -> double widening and double -> float narrowing are exact / round-to-nearest in every FP variant (soft, vfpv4-sp, vfpv5-dp, rp2350).
2. __divdc3's own scaling never overflows for a float input: a numerator scaled by 2^52 for a denominator below DBL_EPSILON still fits double, and a float ratio is never subnormal in double.
3. Result goes through the union with real at offset 0, imag at 4.

**Checked by.**
1. Every variant provides __aeabi_f2d / __aeabi_d2f (soft/dconv.c, vfpv5-dp/conv.c, rp2350/dcp_aeabi.S, vfpv4-sp via dconv.c + f2d_stub.S); `make cross` rebuilt all four static FP libraries.
2. By construction from __divdc3's thresholds: FLT_MAX * 2^52 = 2^180, far below DBL_MAX; smallest float ratio 2^-277, far above DBL_MIN.
3. tests/ir_tests/1164_divsc3_scaling_overflow_nan.c: the four report reproducers and the t1..t4 example, plus ordinary, genuinely-overflowing, subnormal, nonzero/zero, finite/infinite and NaN-numerator neighbours, at -O0/-O1/-O2/-Os.

**Tried.**
- tests/ir_tests/1164_divsc3_scaling_overflow_nan.c: FAIL on the unfixed compiler at every level, PASS after the fix.
- tests/ir_tests/912_complex_div_runtime.c (direct __divsc3/__divdc3 calls, cdivchkf/cdivchkd vectors and Annex G recoveries): PASS.

**Open.**  1-ulp differences against the hosts' correctly rounded results were not classified by the report (Smith's algorithm itself); computing in double reduces them but the card does not claim correct rounding.  The hard-float path (libgcc) is outside this file.
