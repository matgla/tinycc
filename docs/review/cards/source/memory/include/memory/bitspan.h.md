# source/memory/include/memory/bitspan.h

## `tcc_bitspan_zero`

- hash: 475abe01c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears n words.

**Needs.**
1. words has n writable words

**Checked by.**
1. callers: regalloc_phi.c:1357,1662 pass rows of nw/ngw words (RaLiveMatrix_row)

**Tried.**  Trivial. Program p1.c (nested loops, 20 live vregs) ran it, same.

**Open.**  nothing

## `tcc_bitspan_copy`

- hash: 8d22dec76d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies n words from source to destination.

**Needs.**
1. both spans have n words
2. spans equal or disjoint (not partially overlapping)

**Checked by.**
1. callers: regalloc_phi.c:1667,1674 copy between distinct rows/buffers
2. same

**Tried.**  Trivial.

**Open.**  nothing

## `tcc_bitspan_or`

- hash: 73894a4936
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  destination |= source over n words.

**Needs.**
1. both spans have n words

**Checked by.**
1. callers: regalloc_phi.c:1358,1670, regalloc_scan.c:601 pass equal widths

**Tried.**  Trivial.

**Open.**  nothing

## `tcc_bitspan_or_andnot`

- hash: 7e5c24309a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  destination = gen | (in & ~kill) per word; returns 1 if any word changed (the fixpoint flag).

**Needs.**
1. all four spans have n words
2. destination does not partially overlap the inputs (word-wise aliasing is fine: each word read before written)
3. return value is exact so the fixpoint loop terminates only when stable

**Checked by.**
1. callers: regalloc_phi.c:1359, regalloc_scan.c:603 pass rows of one width (nw/bw) and distinct matrices; line 51-53 sets changed on every difference, never clears it

**Tried.**  p1.c (nested loops, many vregs, 8/8 lines ran): tcc -O0..-O3 agree with hosts.

**Open.**  nothing

## `tcc_bitspan_and_popcount`

- hash: 4d3ca1cc9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  popcount(a & b) across n words as int.

**Needs.**
1. a and b have n words
2. result fits int

**Checked by.**
1. no caller found; n words each add <=64, int overflow only past 2^25 words

**Tried.**  Trivial; unused, did not run. Opus verification: its only occurrence in source/ is its definition in bitspan.h, no caller, so no program can reach it.

**Open.**  nothing

## `tcc_bitspan_set`

- hash: 317c54c54a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets bit number bit.

**Needs.**
1. bit>>6 < words in span
2. shift count bit&63 < 64 (always)

**Checked by.**
1. callers: regalloc_phi.c:1345,1346,1669 guard ud/dense[d]/use_g with table bounds; (uint64_t)1 avoids 32-bit shift

**Tried.**  Trivial.

**Open.**  nothing

## `tcc_bitspan_reset`

- hash: abd6f9e214
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears bit number bit.

**Needs.**
1. bit>>6 < words in span

**Checked by.**
1. callers: regalloc_phi.c:1668,1752 use def_g and d<tbl indices

**Tried.**  Trivial.

**Open.**  nothing

## `tcc_bitspan_test`

- hash: dae08584f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns bit number bit as 0 or 1.

**Needs.**
1. bit>>6 < words in span

**Checked by.**
1. callers: regalloc_phi.c:1345,1752 guard with bounds

**Tried.**  Trivial.

**Open.**  nothing

## `tcc_bitspan_ctz64`

- hash: 3c84814ed6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of lowest set bit of a 64-bit word via two 32-bit ctz.

**Needs.**
1. bits != 0 (else __builtin_ctz(0) of the high half gives 32 on the tcc.h fallback, undefined on hosts)

**Checked by.**
1. callers: regalloc_phi.c:2038 and regalloc_scan.c:1076-1078 loop only while bits != 0 (for (; bits; bits &= bits-1))

**Tried.**  Deciding only by the nonzero precondition; held by both loops.

**Open.**  nothing
