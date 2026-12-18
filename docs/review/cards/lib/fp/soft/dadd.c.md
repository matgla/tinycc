# lib/fp/soft/dadd.c

## `__aeabi_dadd`

- hash: e12aafce2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns the IEEE 754 binary64 sum of `a` and `b`, rounded to nearest-even.

**Needs.**
1. A NaN operand gives a quiet NaN.
2. inf + inf of one sign and inf + finite give that infinity; inf + -inf gives NaN.
3. Zeros: -0 + -0 is -0, other zero pairs are +0, and x + 0 is x.
4. Subnormals have effective exponent 1 and no implicit bit.
5. Alignment keeps every dropped bit as sticky, and no 64-bit shift count is outside 0..63.
6. The mantissas with 3 extra bits do not overflow 64 bits, and 3 bits are enough to round after a subtraction.
7. With unlike signs the smaller magnitude is subtracted from the larger and the result takes the larger one's sign.
8. Exact cancellation gives +0.
9. Normalisation, subnormal results, ties to even and overflow to infinity are right.
10. The dynamic rounding mode is round-to-nearest.

**Checked by.**  Line numbers are those of the review listing (code.md).
1. NOTHING for quieting (lines 69, 77, 92 copy the bits); C23 Annex F (F.2.1) does not define signalling NaNs, so this is an IEEE 754 nicety, not a C miscompile (dadd-snan-not-quieted.md rejected at verification). NaN propagation itself: 65-94.
2. 73-87, 89-94
3. 102-116
4. 121-128
5. 154-169
6. 151-152 (sum below 2^57); 158, 167 (sticky)
7. 154-175 (alignment), 187-196
8. 199-203
9. 210, `soft_common.h: sfp_round_pack_double`
10. NOTHING (the function reads no rounding mode)

**Tried.**
- 1: `out/snan.c`, `out/snan2.c`: o0 (the result keeps the signalling bit pattern); not a bug in C terms, see Checked by 1.
- 10: nothing run.
- 2-9, attacked, not guarded by this: `out/corners.c` (396 x 396 boundary values, add and sub, hashed results): same, 68 of 68 lines ran.
- 2-9: `out/random.c` (200000 random pairs with close, tiny and huge exponents and near-cancellation, add and sub): same, 54 of 68 lines.

**Open.**
- NaN payload and sign were canonicalised in the sweeps, so they were not compared.
- Floating-point exception flags are not raised by this code; not tested.
- Whether any libc here lets `fesetround` select another mode for soft float was not checked (condition 10).
- The line coverage comes from the judge's coverage build of the runtime (gcc under QEMU).
- The complex-arithmetic callers in `arm-thumb-fp.c` and the non-soft FP variants were not reviewed.

## `__aeabi_dsub`

- hash: 725903aefd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a - b as __aeabi_dadd(a, b with its sign bit flipped).

**Needs.**
1. The flip changes only bit 63 of b (all 64 bits read and written, no word swap or truncation).
2. a - (+0) / a - (-0) and 0 - 0 signs follow IEEE (+0 - +0 = +0, -0 - +0 = -0): follows from dadd's zero rule on the flipped operand.
3. NaN/inf operands: flipping a NaN's sign keeps it a NaN; inf - inf gives NaN, inf - (-inf) gives inf.
4. x - x is exactly +0 (dadd cancellation).
5. Argument/return passing of the two doubles in R0:R1, R2:R3 matches the AEABI.
6. The rest of dadd (alignment, sticky, rounding, subnormals) is correct for the negated operand.

**Checked by.**
1. dadd.c:224 (uint64_t xor with DOUBLE_SIGN_BIT, via union)
2. dadd.c:102-116 (in dadd, not dsub)
3. dadd.c:65-94 (in dadd)
4. dadd.c:199-203 (in dadd)
5. NOTHING (compiler-generated prologue; exercised by tests only)
6. NOTHING in this function (dadd's own card)

**Tried.**
5: t1.c (20 special values, all 400 pairs: zeros, subnormals, boundaries, inf, NaN) and t2.c (3000 random/near-equal/extreme-exponent pairs): judge "same", 4/4 lines ran.
6: same programs; only the dsub path was attacked, dadd internals not reviewed here.

**Open.**  DOUBLE_SIGN_BIT definition not viewed (a 64-bit constant is assumed); NaN sign/payload was only compared as "is NaN". Weak: a 4-line wrapper.

## `__aeabi_dneg`

- hash: 06a4cfabe2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `a` with its IEEE-754 binary64 sign bit inverted and all exponent and significand bits unchanged.

**Needs.**

1. Only bit 63 (`DOUBLE_SIGN_BIT`) is inverted; bits 62..0 are preserved unchanged across `±0.0`, subnormals, normals, `±inf`, and NaNs without quieting or trapping.
2. The `union { double d; uint64_t u; }` copy lowers correctly in the soft-float AAPCS (`r0:r1` in, `r0:r1` out) without an armv8m union-store drop.

**Checked by.**

1. `dadd.c:235-237` (`ua.u ^= DOUBLE_SIGN_BIT`, where `DOUBLE_SIGN_BIT` is `1ULL << 63` in `soft_common.h:15` / `fp_abi.h:53`).
2. `lib/fp/build/soft/dadd.o` lowers `dadd.c:228-238` to `eor.w r1, r1, #0x80000000; bx lr` (no stack union store).

**Tried.**

- `out/atk_dneg.c`: verified `-a` and explicit `__aeabi_dneg(a)` across `±0.0`, `±min_subnormal`, `±max_subnormal`, `DBL_MIN`, `±DBL_MAX`, `±inf`, `±qNaN`, `±1.0` (`judge` hosts and tcc `-O0/-O1/-O2/-Os` all agreed on raw bits; `run.py` under QEMU exited 0 with matching bits; `judge` reported `missed` because `dadd.ci` records 0 line entries for the 2-instruction leaf).

**Open.**  sNaN bit-preservation on C unary `-a` was not tested in `judge` because `gcc -O2` quieted `volatile double` sNaN on x87/host (`7ff0000000000001 -> fff8000000000001`), though `__aeabi_dneg` preserves bit 51 (`fff0000000000001`).
