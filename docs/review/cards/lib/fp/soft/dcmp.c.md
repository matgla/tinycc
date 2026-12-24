# lib/fp/soft/dcmp.c

## `dcmp_core`

- hash: 77881356ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns -1/0/1 for a<b, a==b, a>b and 2 if either operand is NaN, from the raw bits.

**Needs.**  1. NaN (exp 0x7FF, mant != 0) on either side gives 2.
2. +0 and -0 compare equal.
3. Different signs: the negative one is smaller (any zero/nonzero mix is covered once both-zero is out).
4. Same sign: magnitude order, inverted for negatives; inf and subnormals follow bit order.

**Checked by.**  1. lines 24-25. 2. lines 28-29. 3. lines 35-38. 4. lines 43-52 (sign-magnitude bits are monotonic in magnitude).

**Tried.**  t1.c: all 16x16 pairs of zeros, subnormals, min normal, +-1, +-2, max, inf, NaNs (qNaN and sNaN with sign) through all six relations; judge 'same', 18 of 18 lines ran.

**Open.**  The caller from dcmp_asm.S was not read.

## `__aeabi_dcmpeq`

- hash: 83e466974a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if a == b, else 0 (also 0 for NaN).

**Needs.**  none beyond the types

**Checked by.**  Trivial: tests r == 0 (NaN gives 2, so 0); dcmp_core's 2 matches nothing.

**Tried.**  none (covered by t1.c, same).

**Open.**  nothing

## `__aeabi_dcmplt`

- hash: 85db675437
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if a < b, else 0 (also 0 for NaN).

**Needs.**  none beyond the types

**Checked by.**  Trivial: tests r == -1; dcmp_core's 2 matches nothing.

**Tried.**  none (covered by t1.c, same).

**Open.**  nothing

## `__aeabi_dcmple`

- hash: 9cdc1e81dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if a <= b, else 0 (0 for NaN).

**Needs.**  none beyond the types

**Checked by.**  Trivial: r in {-1,0} resp. {1,0}; NaN code 2 excluded.

**Tried.**  none (t1.c, same).

**Open.**  nothing

## `__aeabi_dcmpgt`

- hash: 6478fd4a43
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if a > b, else 0 (also 0 for NaN).

**Needs.**  none beyond the types

**Checked by.**  Trivial: tests r == 1; dcmp_core's 2 matches nothing.

**Tried.**  none (covered by t1.c, same).

**Open.**  nothing

## `__aeabi_dcmpge`

- hash: 111092c766
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if a >= b, else 0 (0 for NaN).

**Needs.**  none beyond the types

**Checked by.**  Trivial: r in {-1,0} resp. {1,0}; NaN code 2 excluded.

**Tried.**  none (t1.c, same).

**Open.**  nothing

## `__aeabi_dcmpun`

- hash: 890059c33a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if either operand is NaN, else 0.

**Needs.**  none beyond the types

**Checked by.**  Trivial: r == 2.

**Tried.**  Not run by t1.c (no caller emitted __aeabi_dcmpun for a!=a); NaN code 2 verified through the other relations. out/u1.c (Opus verification): __builtin_isunordered on doubles (NaN/-NaN/inf/zeros) calls __aeabi_dcmpun at -O0 and -O1; judge 'same', 2 of 2 lines ran.

**Open.**  nothing
