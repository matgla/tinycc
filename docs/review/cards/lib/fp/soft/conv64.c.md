# lib/fp/soft/conv64.c

## `__aeabi_f2ulz`

- hash: 8960335410
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Truncating float to uint64: 0 for negative/zero/denormal/NaN/Inf/<1, ~0 for >=2^64, else mantissa shifted.

**Needs.**
1. exp field in 1..254 decoded with bias 127
2. shift = e-23 stays within 0..40 left or 1..23 right (no shift >= 64)
3. helpers float_sign/exp/mant are correct

**Checked by.**
1. lines 35-41
2. lines 44-54 (e<64 so shift<=40; the shift>=64 test at 50 is dead)
3. soft_common.h helpers (plain shifts and masks)

**Tried.**  out/p1.c: table of boundary values (0.5, 1.5, 2^23 edges, 2^32, 2^52 edges, 2^63-ulp, 2^63, 2^64, negatives) through all four at tcc levels vs hosts: same. Lines 34-38, 45, 51 not reached (negative, NaN, denormal, dead branch); read by hand.

**Open.**  Saturation for negative/NaN/overflow is a choice (C leaves it undefined).

## `__aeabi_f2lz`

- hash: 4f04f6fa63
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Truncating float to int64, saturating at INT64_MIN/MAX, 0 for NaN/Inf/zero/denormal/<1.

**Needs.**
1. e>=63 saturates by sign (-2^63 exactly gives INT64_MIN, correct)
2. magnitude <2^63 so negation is safe
3. shifts in range

**Checked by.**
1. line 80-81
2. line 80 bound
3. lines 83-88 (shift in -23..39)

**Tried.**  out/p1.c: table of boundary values (0.5, 1.5, 2^23 edges, 2^32, 2^52 edges, 2^63-ulp, 2^63, 2^64, negatives) through all four at tcc levels vs hosts: same. Lines 72-74 not reached.

**Open.**  Inf returns 0, not saturation; undefined in C, ARM RTABI says saturate but not required here.

## `__aeabi_d2ulz`

- hash: 08bb8d8da2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Truncating double to uint64: 0 for negative/<1/denormal/NaN/Inf, ~0 for >=2^64, else mantissa shifted via __aeabi_llsl/llsr.

**Needs.**
1. exp decoded with bias 1023
2. shift in 0..11 (left) or 1..52 (right), within the helpers' contracts
3. __aeabi_llsl/llsr right for counts 1..52 and 0..11

**Checked by.**
1. lines 110-116
2. lines 119-129 (shift>=64 test at 125 is dead)
3. lib/armeabi.c llsl/llsr: b>=32 and 0<b<32 branches checked by hand; b==0 left unchanged

**Tried.**  out/p1.c: table of boundary values (0.5, 1.5, 2^23 edges, 2^32, 2^52 edges, 2^63-ulp, 2^63, 2^64, negatives) through all four at tcc levels vs hosts: same. Lines 109-113, 120, 126 not reached.

**Open.**  Helpers in armeabi.c are another function group; only their use here was read.

## `__aeabi_d2lz`

- hash: b6291ddedf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Truncating double to int64, saturating at INT64_MIN/MAX at e>=63, 0 for NaN/Inf/zero/denormal/<1.

**Needs.**
1. e>=63 saturates by sign
2. magnitude <2^63 so negation is safe
3. shift 0..11 left, 1..52 right through llsl/llsr

**Checked by.**
1. lines 156-157
2. line 156 bound
3. lines 159-164

**Tried.**  out/p1.c: table of boundary values (0.5, 1.5, 2^23 edges, 2^32, 2^52 edges, 2^63-ulp, 2^63, 2^64, negatives) through all four at tcc levels vs hosts: same. Lines 148-150 not reached.

**Open.**  Inf returns 0 rather than saturating.
