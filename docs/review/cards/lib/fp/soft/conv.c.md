# lib/fp/soft/conv.c

## `__aeabi_f2iz`

- hash: c49df987f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Truncates a float to int toward zero; 0 for zero/denormal/|x|<1/NaN/Inf, saturates for exponent >= 31.

**Needs.**  1. exp in 1..254 and actual_exp 0..30 gives shift in -23..7, so mant<<shift fits 31 bits and the negation cannot overflow.
2. Out-of-range input is undefined in C, so the Inf -> 0 and NaN -> 0 choices are not observable by a valid program.

**Checked by.**  1. lines 25-27, 37, 41 bound the exponent before the shifts (46-55).
2. NOTHING needed (C UB; ARM hardware would give INT_MAX for +Inf, this returns 0 - line 26).

**Tried.**  a.c (one program, 4 functions): boundary floats (subnormal, 0.99999994, 1.5, -1.5, 2^23, 2^24-1, 2^31-ulp, -2^31, 2^32-ulp), ints/uints around 2^24 ties, INT_MIN/INT_MAX, UINT_MAX and rounding carry cases; judge: same, 17/17 and 12/12 lines of the i2f/ui2f ran, f2iz 20/21, f2uiz 20/22.

**Open.**  Inf -> 0 differs from the AEABI/hardware saturation; only reachable from UB source.

## `__aeabi_f2uiz`

- hash: c4ce5d243f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Truncates a float to unsigned toward zero; 0 for negative, NaN, Inf, zero, denormal, |x|<1; 0xFFFFFFFF for exponent >= 32.

**Needs.**  1. Negative values in (-1,0) give 0 (the only valid negative inputs).
2. actual_exp 0..31 gives shift -23..8, mant<<shift fits 32 bits.

**Checked by.**  1. line 75 (sign -> 0), which also covers -0.0 and negative denormals.
2. lines 79-90 bound the exponent before shifting at 93-97.

**Tried.**  a.c (one program, 4 functions): boundary floats (subnormal, 0.99999994, 1.5, -1.5, 2^23, 2^24-1, 2^31-ulp, -2^31, 2^32-ulp), ints/uints around 2^24 ties, INT_MIN/INT_MAX, UINT_MAX and rounding carry cases; judge: same, 17/17 and 12/12 lines of the i2f/ui2f ran, f2iz 20/21, f2uiz 20/22.

**Open.**  +Inf -> 0 instead of UINT_MAX (line 80), only reachable from UB source.

## `__aeabi_i2f`

- hash: c4b0667729
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts a signed int to float, round-to-nearest-even.

**Needs.**  1. |a| computed without overflow for INT_MIN.
2. Mantissa aligned so MSB sits at bit 26 with sticky folded into bit 0 when shifting right.
3. Exponent passed to sfp_round_pack_float matches the MSB position; carry on round-up handled.

**Checked by.**  1. line 126 (unsigned negate).
2. lines 142-146 with sfp_shr_sticky32 (soft_common.h:224).
3. line 148 with sfp_round_pack_float's carry handling (soft_common.h:253ff).

**Tried.**  a.c (one program, 4 functions): boundary floats (subnormal, 0.99999994, 1.5, -1.5, 2^23, 2^24-1, 2^31-ulp, -2^31, 2^32-ulp), ints/uints around 2^24 ties, INT_MIN/INT_MAX, UINT_MAX and rounding carry cases; judge: same, 17/17 and 12/12 lines of the i2f/ui2f ran, f2iz 20/21, f2uiz 20/22.

**Open.**  nothing

## `__aeabi_ui2f`

- hash: 2d586b4304
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts an unsigned int to float, round-to-nearest-even.

**Needs.**  1. Same alignment/sticky/exponent conditions as __aeabi_i2f; a==0 handled before clz.

**Checked by.**  1. lines 161, 174-178, 180 (same helpers as i2f).

**Tried.**  a.c (one program, 4 functions): boundary floats (subnormal, 0.99999994, 1.5, -1.5, 2^23, 2^24-1, 2^31-ulp, -2^31, 2^32-ulp), ints/uints around 2^24 ties, INT_MIN/INT_MAX, UINT_MAX and rounding carry cases; judge: same, 17/17 and 12/12 lines of the i2f/ui2f ran, f2iz 20/21, f2uiz 20/22.

**Open.**  nothing
