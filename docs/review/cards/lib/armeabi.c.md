# lib/armeabi.c

## `__tcc_aeabi_uldivmod_helper`

- hash: 9589dab4b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Computes the 64-bit unsigned quotient and remainder of n/d into four u32 out-pointers (0/0 when d == 0), using 32-bit-only Knuth/Hacker's-Delight divlu steps.

**Needs.**
1. d_hi==0 branch: k = n_hi mod d_lo < d_lo, so the (k:n_lo)/v two-digit step has un32 < v (divlu precondition).
2. Normalisation shift s is in 0..31 (d_lo != 0), so `n_lo >> (32-s)` is never a shift by 32 (guarded by `s ?`).
3. Digit estimate loops: q1*vn0 does not overflow 32 bits (q1 <= 0xFFFF checked first via `||`), rhat<<16 does not overflow (rhat <= 0xFFFF).
4. un21 = (un32<<16)+un1-q1*v is correct modulo 2^32 (true value < v).
5. n < d branch returns q=0, r=n.
6. d_hi != 0 branch: v top bit set, u1 = n_hi>>1 < v, so divlu precondition holds; shift 31-s is in 0..31.
7. Estimate q0 (after decrement) is <= true quotient and at most 1 below, so one correction suffices.
8. 32x32->64 product plus q0*d_hi gives p = q0*d without overflow, p <= n, so rem does not borrow.
9. Out-pointers written once at the end; d==0 gives zeros.

**Checked by.**
1. 285-289 (the n_hi >= d_lo peel)
2. 321 (`s ? ... : k`), 387 (`if (s)`); 322 shift by s<=31 is fine
3. 328, 339, 403, 414 (`q1 > 0xFFFF ||` first; break at 332/343/407/418 when rhat > 0xFFFF)
4. NOTHING beyond modular arithmetic reasoning (335, 410); tested only
5. 350-354
6. 392-399 (u1 < 2^31 <= v), 422
7. 422-424, 437-442
8. 427-436
9. 450-453, 276 (d==0 skips all work)

**Tried.**
- out/t1-t4.c: 60000 random operand quadruples each (bit-width-shaped, near 0xFFFFFFFF, near 0x80000000, single-high-bit mixes), a verbatim copy of the function (my_divmod) and the library's real helper (via 64-bit / and %) against a shift-subtract reference: all same, 116/116 lines ran, at every level.
- out/u1-u4.c: the same with 150000 quadruples, other seeds and mode mixes: same.
- Conditions 4 and 7 rest on the algebra plus these random runs (no exhaustive proof).

**Open.**  d == 0 was not exercised (the callers in the .S wrapper were not read). Random, not exhaustive, coverage of the rare correction-loop paths (rhat > 0xFFFF break). Weak on adversarial inputs: no bug found, no guard proven beyond the above. No compiler bug triggered.

## `__aeabi_lcmp`

- hash: dfc957e106
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Signed 64-bit compare of (lo,hi) word pairs; returns -1/0/1.

**Needs.**  1. a_lo:a_hi = r0:r1, b_lo:b_hi = r2:r3 (little-endian EABI).
2. High words compared signed, low words unsigned.

**Checked by.**  1. ABI by callers (arm-thumb-call.c). 2. lines 522-537: int hi, unsigned lo.

**Tried.**  out/a.c inlines its compares; out/b.c is `missed` because the runtime coverage build is arm-none-eabi-gcc, where `#ifdef __TINYC__` is false. out/b2.c (b.c with `#if defined(__TINYC__) || defined(__arm__)`, opus verification) calls it directly on 11x11 boundary pairs: same, 10 of 10 lines ran.

**Open.**  Whether value_tracking.c constant-folds with the same sign convention.

## `__aeabi_ulcmp`

- hash: 10c8d480a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unsigned 64-bit compare of word pairs; returns -1/0/1.

**Needs.**  1. Word order as lcmp.
2. All words unsigned.

**Checked by.**  1. ABI. 2. lines 546 (unsigned params), 549-557.

**Tried.**  out/b2.c (11x11 boundary pairs): same, 10 of 10 lines ran.

**Open.**  nothing

## `__aeabi_clz`

- hash: b6fbde5921
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Count leading zeros of a 32-bit value, 32 for 0.

**Needs.**  1. x==0 handled; otherwise loop terminates at the top set bit.

**Checked by.**  1. line 568.

**Tried.**  out/b2.c (1<<s, 0xffffffff>>s, 0): same, 8 of 8 lines ran.

**Open.**  nothing

## `__aeabi_llsr`

- hash: 9720d0954c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Logical right shift of a 64-bit value by b in 0..63.

**Needs.**  1. 0 <= b < 64 (caller; larger counts are undefined in C).
2. b==0 must avoid the shift by 32.
3. unsigned shifts only.

**Checked by.**  1. caller. 2. line 588 (b != 0). 3. casts on 585, 590, 591.

**Tried.**  out/b2.c (11 values x counts 0..63): same, 9 of 9 lines ran.

**Open.**  Negative b / b>=64 are not handled (UB in C).

## `__aeabi_llsl`

- hash: 895008d6f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Left shift of a 64-bit value by b in 0..63.

**Needs.**  1. 0 <= b < 64.
2. b==0 avoids shift by 32.

**Checked by.**  1. caller. 2. line 606.

**Tried.**  out/b2.c (11 values x counts 0..63): same, 9 of 9 lines ran.

**Open.**  Same count-range question as llsr.

## `__aeabi_lasr`

- hash: a7dccc0d37
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Arithmetic right shift of a 64-bit value by b in 0..63.

**Needs.**  1. 0 <= b < 64.
2. b==0 avoids shift by 32.
3. high word shifted signed, low word unsigned.

**Checked by.**  1. caller. 2. line 624. 3. casts at 621-627.

**Tried.**  out/b2.c (11 values x counts 0..63, negative high words): same, 9 of 9 lines ran.

**Open.**  nothing

## `__aeabi_fneg`

- hash: ffa0014b40
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Flips the sign bit of a float.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  out/b2.c (1.5f, 0.0f): same, 2 of 2 lines ran.

**Open.**  nothing

## `armeabi_clz32`

- hash: 17e81c35ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Count leading zeros of a 32-bit value by binary search.

**Needs.**  1. x==0 returns 32 first.
2. Each step tests the top bits of the already-shifted x.

**Checked by.**  1. line 641. 2. lines 643-665.

**Tried.**  Judge ran 18/19 lines through conversions; values agree with hosts.

**Open.**  nothing

## `armeabi_msb64`

- hash: 7fabe641cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index (0..63) of the highest set bit of a non-zero 64-bit value.

**Needs.**  1. a != 0.

**Checked by.**  1. callers test a==0 first (ul2f, ul2d lines 693/742; l2f, l2d lines 791/849).

**Tried.**  Ran in conversions; correct.

**Open.**  nothing

## `__aeabi_ul2f`

- hash: e3390a3861
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Converts unsigned 64-bit to float, round-to-nearest-even.

**Needs.**  1. a != 0 (msb valid).
2. Single rounding with the low bits kept sticky.
3. Mantissa carry bumps the exponent.
4. shift >= 1 on rounding path so 1<<(shift-1) is defined.

**Checked by.**  1. line 693. 2. lines 715-719 (mask and half taken from the original a). 3. lines 722-726. 4. line 702 (msb<=23 returns early).

**Tried.**  Judge: all 23 lines ran; a.c with rounding ties, carries and 2^63..2^64 values agreed with the hosts. The open double-rounding report concerns libtcc1, not this function.

**Open.**  Denormal/overflow cannot occur for 64-bit input.

## `__aeabi_ul2d`

- hash: a980593058
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Converts unsigned 64-bit to double, round-to-nearest-even.

**Needs.**  1. a != 0.
2. Single rounding.
3. Carry at 1<<53 bumps exponent.
4. shift >= 1.

**Checked by.**  1. line 742. 2. lines 764-768. 3. 771-775. 4. line 751.

**Tried.**  Judge: all 23 lines ran; edge values agreed with hosts.

**Open.**  nothing

## `__aeabi_l2f`

- hash: 4984c33d36
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Converts signed 64-bit to float, round-to-nearest-even.

**Needs.**  1. a != 0.
2. Magnitude correct for LLONG_MIN (unsigned negate).
3. Single rounding, carry handled.
4. shift >= 1.

**Checked by.**  1. line 791. 2. line 802 (negate in unsigned). 3. lines 822-832. 4. line 812.

**Tried.**  Judge: all 28 lines ran; LLONG_MIN, ties and carries agreed with hosts.

**Open.**  nothing

## `__aeabi_l2d`

- hash: 62f9928741
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Converts signed 64-bit to double, round-to-nearest-even.

**Needs.**  1. a != 0.
2. Magnitude correct for LLONG_MIN.
3. Single rounding, carry handled.
4. shift >= 1.

**Checked by.**  1. line 849. 2. line 860. 3. lines 880-890. 4. line 870.

**Tried.**  Judge: all 28 lines ran; agreed with hosts.

**Open.**  nothing

## `aeabi_fneg_impl`

- hash: 685cef94c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a with the sign bit flipped (union punning).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): p3.c (stated output; calls the weak __aeabi_fneg directly) ran 4 of 4 lines, judged same.

**Open.**  nothing

## `aeabi_dneg_impl`

- hash: 1ea0eeb3f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a with the sign bit flipped.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): not reachable: no caller anywhere (lib/armeabi.c has only the definition at 36; __aeabi_dneg comes from the FP library).

**Open.**  nothing

## `aeabi_memcpy_impl`

- hash: ff7c490c2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forward copy of n bytes, by words when both pointers are 4-aligned; returns dest.

**Needs.**
1. non-overlap, or dest below src (forward copy safe)
2. word loop only when both pointers are word aligned
3. tail of n%4 bytes copied bytewise

**Checked by.**
1. caller contract (memcpy UB on overlap); aeabi_memmove_impl line 122 only routes d<s or d>=s+n here
2. line 95
3. line 109

**Tried.**  (Sonnet) p1.c judged "missed"; read: word copy with d<s overlap reads before it writes, so it is safe. No bug found. Verification (Opus): not reachable on the judged target: lib/armeabi.c:74 compiles the memory functions only `#if !defined(__ARM_ARCH_8M__)`; ARMv8-M takes them from arm_mem.S.

**Open.**  nothing beyond the reachability noted in Tried.

## `aeabi_memmove_impl`

- hash: 835f2f1ff9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies n bytes handling overlap: forward via memcpy_impl if d<s or d>=s+n, else backwards bytewise; returns dest.

**Needs.**
1. every overlap with d>s is copied backwards
2. s+n does not wrap

**Checked by.**
1. line 122 and 129-132
2. NOTHING (needs a buffer at the top of the 32-bit address space; unreachable on this target)

**Tried.**  Argument: s+n wrap is not reachable on real memory maps. Verification (Opus): not reachable on the judged target (lib/armeabi.c:74, `!__ARM_ARCH_8M__` only).

**Open.**  nothing

## `__aeabi_memcpy_aligned`

- hash: a2396895d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to aeabi_memcpy_impl.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): not compiled for ARMv8-M (lib/armeabi.c:74).

**Open.**  nothing

## `__aeabi_memcpy`

- hash: dd1df823f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to aeabi_memcpy_impl; returns dest.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): not compiled for ARMv8-M (lib/armeabi.c:74).

**Open.**  nothing

## `__aeabi_memmove`

- hash: 59e9e7a4d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to aeabi_memmove_impl.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): not compiled for ARMv8-M (lib/armeabi.c:74).

**Open.**  nothing

## `__aeabi_memmove4`

- hash: 6c003b001c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to aeabi_memmove_impl.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): not compiled for ARMv8-M (lib/armeabi.c:74).

**Open.**  nothing

## `__aeabi_memmove8`

- hash: 711809d8a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to aeabi_memmove_impl.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): not compiled for ARMv8-M (lib/armeabi.c:74).

**Open.**  nothing

## `__aeabi_memset`

- hash: 79f9e2d476
- status: draft
- report: aeabi-memset-args-swapped-in-const-string-eval.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills n bytes with (unsigned char)c, by words when dest is word aligned; returns dest.

**Needs.**
1. argument order is (dest, n, c), not memset order
2. word pattern replicates the byte in all 4 lanes
3. tail bytes stored bytewise

**Checked by.**
1. signature line 168; compiler callers must swap (see report)
2. lines 181-184
3. line 195

**Tried.**  (Sonnet) p1.c judged "missed". Verification (Opus): not compiled for ARMv8-M (lib/armeabi.c:74); the report named on the report line is the already filed docs/bugs one.

**Open.**  nothing beyond the reachability noted in Tried.

## `__aeabi_memclr`

- hash: 72a7d40c4f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Zeroes n bytes via __aeabi_memset.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verification (Opus): not compiled for ARMv8-M (lib/armeabi.c:74).

**Open.**  nothing

## `__aeabi_uidiv`

- hash: 5dbf2b78d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unsigned 32-bit quotient by restoring division; 0 for divisor 0.

**Needs.**
1. divisor nonzero (else 0)
2. r<<1|bit does not overflow 32 bits

**Checked by.**
1. line 213
2. NOTHING

**Tried.**  Hand analysis only: r<denominator before each shift, so r<<1|bit overflows 32 bits only if r>=2^31, but r is a prefix of the numerator and r>=2^31 forces it to be the full numerator at i=0, so no bit is lost. (Sonnet) not run. Verification (Opus): p3.c (stated output; direct calls, the compiler itself emits udiv on Cortex-M33) ran 10 of 11 lines (all but the divisor-0 return), judged same.

**Open.**  nothing beyond the reachability noted in Tried.

## `__aeabi_idiv`

- hash: 6391583526
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Signed 32-bit quotient truncating toward zero via uidiv; 0 for divisor 0.

**Needs.**
1. divisor nonzero
2. INT_MIN numerator / divisor negation wraps (no trap)
3. sign of result = xor of signs

**Checked by.**
1. line 233
2. relies on wraparound of -numerator (line 241, 246) and -(int)q (249); compiled by tcc at -O0.. where it wraps; NOTHING stronger
3. lines 240, 245

**Tried.**  (Sonnet) thought unreachable from the judge. -numerator for INT_MIN is signed overflow in C; the compiler would have to fold it as UB to break it, and tcc does not. Verification (Opus): p3.c (direct calls incl. INT_MIN / 2 and INT_MAX / -1) ran 13 of 14 lines (all but the divisor-0 return), judged same.

**Open.**  nothing beyond the reachability noted in Tried.

## `u64_neg`

- hash: d26e55eb72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Two's-complement negation of the 64-bit value (lo,hi) in place.

**Needs.**
1. carry into hi iff the new lo is 0

**Checked by.**
1. line 475 (*lo == 0 after the negation is true exactly when the old lo was 0)

**Tried.**  Verification (Opus): p1.c ran 4 of 4 lines (called from __tcc_aeabi_ldivmod_helper), judged same.

**Open.**  nothing

## `__tcc_aeabi_ldivmod_helper`

- hash: b2575ab351
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Signed 64-bit divide: negates operands to unsigned, calls the unsigned helper, negates quotient (signs differ) and remainder (numerator negative).

**Needs.**
1. q negative iff exactly one operand negative
2. remainder has the sign of the numerator
3. zero divisor gives 0/0 (negation of 0 stays 0)
4. INT64_MIN operands wrap correctly
5. q_lo/q_hi/r_lo/r_hi do not alias the inputs

**Checked by.**
1. lines 489, 495 (xor)
2. line 491, 504
3. unsigned helper line 276 and u64_neg(0)=0
4. u64_neg of 2^63 stays 2^63 as unsigned
5. caller contract (armeabi_divmod.S)

**Tried.**  p1.c: 13x14 operand pairs including INT64_MIN, -1, 0, 2^32 multiples, 0x1ffffffff: all 20 lines ran and output agrees with the hosts at all levels (same).

**Open.**  nothing
