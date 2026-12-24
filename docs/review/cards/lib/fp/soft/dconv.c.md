# lib/fp/soft/dconv.c

## `__aeabi_i2d`

- hash: 32c310f59f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts an int to the IEEE double bit pattern exactly (every int fits in 53 bits, no rounding).

**Needs.**
1. a == 0 gives +0.
2. abs_a is the magnitude, including INT_MIN (0x80000000 after wrap).
3. clz32 is right for nonzero input, so msb_pos is 0..31.
4. __aeabi_llsl shifts correctly for counts 21..52 (both the <32 and >=32 branch).
5. The implicit bit is masked out and exp = 1023 + msb_pos fits in 11 bits.

**Checked by.**
1. line 22.
2. lines 30-38; INT_MIN relies on -a wrapping (line 33, UB in C but wraps in tcc; judged INT_MIN correct).
3. line 22 excludes 0; soft_common.h clz32.
4. lib/armeabi.c __aeabi_llsl lines 601-609.
5. line 49 and make_double masks.

**Tried.**  Judge a.c: 0, +-1, 2, INT_MAX, INT_MIN, INT_MIN+1, powers of 2, +-12345; all 16 lines ran, same at all levels.

**Open.**  nothing.

## `__aeabi_ui2d`

- hash: 24693bd3bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts an unsigned int to the exact double bit pattern.

**Needs.**
1. a == 0 gives +0.
2. msb_pos 0..31 from clz32 of a nonzero value.
3. llsl count 21..52 correct; the cast (long long)a does not sign-extend (a is unsigned, so zero-extends).
4. Mantissa mask and exponent fit.

**Checked by.**
1. line 64.
2. line 64 and clz32.
3. unsigned to long long conversion in the C front end; armeabi.c llsl.
4. line 76, make_double.

**Tried.**  Judge a.c with 0, 1, 2, 0x7fffffff, 0x80000000, 0xffffffff, 0x12345678: same everywhere; 11 of 11 lines ran.

**Open.**  nothing.

## `__aeabi_d2iz`

- hash: 1871ca1927
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts a double to int truncating toward zero, returning 0 for NaN/Inf/zero/denormal/|x|<1 and saturating for |x| >= 2^31.

**Needs.**
1. exp 0x7FF and exp 0 give 0 (NaN/Inf are UB in C; denormals truncate to 0 correctly).
2. actual_exp < 0 means |x| < 1, so 0.
3. actual_exp >= 31 saturates by sign (-2^31 exactly gives INT_MIN, correct).
4. For 0 <= actual_exp <= 30 the shift is negative (-22..-52) and llsr drops the fraction (truncation).
5. Negation of result <= 2^31-1 does not overflow.

**Checked by.**
1. lines 98, 100.
2. line 107.
3. line 109.
4. line 113-118; the shift >= 0 branch (line 116) is dead since actual_exp <= 30.
5. result < 2^31 follows from line 109.

**Tried.**  Judge a.c: 0.5, 0.99999, 1.5, -1.5, -0.5, 2147483647.9, -2147483648.0, -2147483647.9, 123456.789, 5e-324, 1e-300: same at all levels. Lines 99 (NaN/Inf) and 116 not run: UB input and dead branch.

**Open.**  Inf/NaN return 0 rather than saturating; out of C's defined range.

## `__aeabi_d2uiz`

- hash: 5ad7650898
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts a double to unsigned int truncating toward zero; negative inputs give 0, large saturate to 0xFFFFFFFF.

**Needs.**
1. Negative values in (-1,0) give 0 (defined); more negative are UB so 0 is fine.
2. NaN/Inf/zero/denormal give 0.
3. actual_exp < 0 gives 0.
4. actual_exp 0..31 shifts right by 21..52 and the 32-bit result is exact (2^32-1 fits).
5. actual_exp >= 32 saturates.

**Checked by.**
1. line 138.
2. lines 140, 142.
3. line 149.
4. lines 154-157 (llsl branch dead for actual_exp <= 31).
5. line 151.

**Tried.**  Judge a.c: 0.5, 1.5, 2147483648.0, 4294967295.0, 4294967295.9, 0.9999999999999999, -0.5, 123456.789: same at all levels. Lines 141, 152, 156 not run: Inf/NaN, out-of-range (UB) and a dead branch.

**Open.**  nothing.

## `__aeabi_f2d_bits`

- hash: d21ad1ff04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Widens raw float bits to the exact double bit pattern, normalising float subnormals.

**Needs.**
1. Inf/NaN keep sign, payload (mant<<29) and exponent 0x7FF.
2. Signed zero is preserved.
3. Subnormal: msb_pos from clz32 of nonzero mant; exponent 874+msb_pos; llsl count 30..52 and mask removes the leading 1.
4. Normal: exponent exp+896 and mantissa mant<<29 split in words.

**Checked by.**
1. lines 182-188.
2. lines 189-195.
3. lines 197-211 (mant nonzero by line 189; arithmetic checked: value = 2^(msb-149), double exp = msb+874).
4. lines 214-219.

**Tried.**  Judge a.c: +-0, 1, 0x7fffff, 0x400000, FLT_MIN, +-1.0, FLT_MAX, +-Inf, 3, 0x80000001, 0x34000000: same at all levels, 23 of 23 lines ran.

**Open.**  NaN payload not compared against hosts beyond Inf (no NaN input judged).

## `__aeabi_d2f`

- hash: 86b50ce1a4
- status: draft
- report: nan-payload-low-bits-d2f-becomes-inf.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Converts a double (bits) to a float, round-to-nearest-even, with gradual underflow and overflow to Inf.

**Needs.**
1. NaN input yields a NaN (non-zero float mantissa, quiet), Inf yields Inf.
2. Zero keeps its sign.
3. The 53-bit significand narrows to 23+3 bits with every dropped bit folded into sticky.
4. The exponent rebias cannot wrap; double subnormals (src_exp = 1) go through the same path.
5. Float subnormal results are rounded at the reduced precision; carry into the smallest normal works.
6. Round-up carry at the top gives Inf; exp >= 0xFF gives Inf.
7. The compiler's 64-bit shifts and mask code (__aeabi_llsr) compute the right value.

**Checked by.**
1. NOTHING (line 246 builds Inf for any NaN whose mant >> 29 == 0; no quiet bit) - BUG, reported.
2. dconv.c:249-253.
3. dconv.c:279 via soft_common.h sfp_shr_sticky64 (shift 26).
4. dconv.c:261-272 (src_exp = 1 for subnormals); sfp_round_pack_float normalise loops.
5. soft_common.h sfp_round_pack_float: exp <= 0 shift, then exp == 0 carry test.
6. soft_common.h sfp_round_pack_float: mant >> 1, exp >= 0xFF.
7. dconv.c:246 uses __aeabi_llsr (lib/armeabi.c:579); a1/a3 exercised only the non-NaN paths.

**Tried.**
- out/a1.c: 18x12 table of hi/lo patterns (ties, near-ties, subnormal boundary, overflow edge, tiny): same, 19 of 21 lines.
- out/a3.c: 3000 pseudo-random doubles biased to the float subnormal, normal and tie-heavy ranges: same.
- out/a2.c: NaN payloads: o0 (bug above).

**Open.**  Only 3 programs judged; -O1/-O2/-Os only through these programs; no float-abi hard run; no negative-zero / double-subnormal lines (252-253 not reached in a3, reached in a1).
