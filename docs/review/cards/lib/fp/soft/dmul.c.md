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

## `mul64wide`

- hash: 77ef152602
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes the exact 128-bit unsigned product `a * b`, writing the high 64 bits to `*hi` and the low 64 bits to `*lo`.

**Needs.**

1. `hi != NULL`, `lo != NULL`, and `hi != lo` (`*lo` is written before `*hi`, so aliasing would clobber `*lo`).
2. Splitting `a` and `b` into 32-bit halves avoids the armv8m address-taken `u64_words` union miscompile.
3. The four 32x32->64 products, the `2^32`-column sum `mid`, and the `2^64`-column sum `*hi` do not overflow `uint64_t` or drop carries.

**Checked by.**

1. NOTHING in `mul64wide`; guaranteed by `dmul.c:199` (`__aeabi_dmul`: passes distinct locals `&prod_hi, &prod_lo`).
2. `dmul.c:30-31` (direct shift/truncate `(uint32_t)x` and `(uint32_t)(x >> 32)`).
3. `dmul.c:33-45` (`uint64_t` casts on all factors; `mid <= 3 * (2^32 - 1) < 2^34`; `*hi <= (2^32 - 1)^2 + 2*(2^32 - 1) + 2 = 2^64 - 2 < 2^64`).

**Tried.**

- `out/atk_dmul.c`: tested all-1 53-bit mantissas, low/high 32-bit boundaries, `mid` carry-out, exact halfway ties, subnormal underflow/carry, and overflow through `__aeabi_dmul` (`same`, `11 of 11 lines of mul64wide ran`).

**Open.**  Only 53-bit mantissa inputs (bits 53..63 zero) are reachable from `__aeabi_dmul`; full 64-bit inputs (e.g. `0xFFFFFFFFFFFFFFFFULL * 0xFFFFFFFFFFFFFFFFULL`) were not exercised dynamically because `mul64wide` is `static inline` in `dmul.c`.
