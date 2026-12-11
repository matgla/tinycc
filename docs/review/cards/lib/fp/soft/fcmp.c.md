# lib/fp/soft/fcmp.c

## `fcmp_core`

- hash: e829c68ff4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns -1/0/1/2 for a<b, a==b, a>b, unordered, by comparing IEEE-754 bit patterns.

**Needs.**  1. NaN (exp 0xFF, mant != 0) on either side gives 2.
2. +0 and -0 compare equal.
3. Different signs order by sign (both-zero already handled).
4. Same sign: magnitude order as unsigned ints, inverted for negatives (holds for denormals, inf).
5. Arguments arrive as raw float bits (soft-float ABI).

**Checked by.**  1. line 22. 2. line 26. 3. line 33-35. 4. lines 39-48. 5. caller ABI (not checked here).

**Tried.**  p1.c: all pairs of 14 values (zeros, denormals, min normal, +-1, max, inf, NaN) through ==,<,<=,>,>=,!=,unordered at every level: same as hosts, 17 of 17 lines ran. p2.c: NaN via isunordered. Nothing found.

**Open.**  Not looked at: calling from fcmp_asm.S with the flag wrappers; the open report concerns the caller's helper choice, not this function.

## `__aeabi_fcmpeq`

- hash: 0f3c3c4a85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff fcmp_core == 0 (NaN gives 0).

**Needs.**  none beyond the types

**Checked by.**  the code mapping the result; judged by p1.c/p2.c

**Tried.**  p1.c: agrees with hosts (p2.c does not call it; Opus verification).

**Open.**  nothing

## `__aeabi_fcmplt`

- hash: 14e06f82da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff fcmp_core == -1.

**Needs.**  none beyond the types

**Checked by.**  the code mapping the result; judged by p1.c/p2.c

**Tried.**  p1.c, p2.c: agree with hosts.

**Open.**  nothing

## `__aeabi_fcmple`

- hash: 27c5f4638d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff fcmp_core is -1 or 0 (NaN gives 0).

**Needs.**  none beyond the types

**Checked by.**  the code mapping the result; judged by p1.c/p2.c

**Tried.**  p1.c: agrees with hosts (p2.c does not call it; Opus verification).

**Open.**  nothing

## `__aeabi_fcmpgt`

- hash: a253b5b7c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff fcmp_core == 1.

**Needs.**  none beyond the types

**Checked by.**  the code mapping the result; judged by p1.c/p2.c

**Tried.**  p1.c: agrees with hosts (p2.c does not call it; Opus verification).

**Open.**  nothing

## `__aeabi_fcmpge`

- hash: 00b54d2e25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff fcmp_core is 1 or 0.

**Needs.**  none beyond the types

**Checked by.**  the code mapping the result; judged by p1.c/p2.c

**Tried.**  p1.c: agrees with hosts (p2.c does not call it; Opus verification).

**Open.**  nothing

## `__aeabi_fcmpun`

- hash: 9204957abf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 iff fcmp_core == 2.

**Needs.**  none beyond the types

**Checked by.**  the code mapping the result; judged by p1.c/p2.c

**Tried.**  p2.c: isunordered, agrees.

**Open.**  nothing
