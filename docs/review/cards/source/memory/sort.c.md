# source/memory/sort.c

## `tcc_sort_less`

- hash: 63ab2f33e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns whether element i compares strictly below element j, directly or through the pointer array.

**Needs.**
1. i, j < n of the (possibly indirect) array.

**Checked by.**
1. callers: sym_merge and insertion index within [a,b) <= n.

**Tried.**  Trivial.

**Open.**  Nothing.

## `tcc_sort_swap_range`

- hash: d309eb9b6d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Swaps n elements at a with n at b, by pointer slot or by 64-byte chunks.

**Needs.**
1. The ranges [a,a+n) and [b,b+n) do not overlap.
2. Direct elements are small enough that chunking is correct for any size (it is, chunk loop).

**Checked by.**
1. rotate passes disjoint ranges (m-i..m, m..m+j etc., standard Go rotate); sym_merge and insertion use n=1 with a!=b.
2. chunk loop handles any size.

**Tried.**  Standard Go swapRange; judged s8/s12/s16/s24 with full line coverage, same at all levels.

**Open.**  Nothing.

## `tcc_sort_rotate`

- hash: d366389bf4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rotates [a,b) so that [m,b) comes before [a,m) using block swaps.

**Needs.**
1. a < m < b, or at least m-a>0 and b-m>0 (otherwise the loop never ends).

**Checked by.**
1. only caller sym_merge line 128 tests start < m && m < end.

**Tried.**  Matches the Go sort rotate line by line; fuzzed through qsort, no difference.

**Open.**  Nothing.

## `tcc_sort_sym_merge`

- hash: e1931f6d09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stably merges the sorted runs [a,m) and [m,b) in place with SymMerge.

**Needs.**
1. a < m < b.
2. Both runs are already sorted by the same comparison.
3. Binary search bounds start/r stay inside [a,m] / [a,mid].

**Checked by.**
1. callers: qsort line 168-170 (a+block<n) and recursion lines 130/132 test non-empty.
2. insertion blocks and earlier merge passes.
3. start/r follow the Go original (matches line by line).

**Tried.**  Compared against Go symMerge; stability/sortedness checked for n<300/500 with 5..1000 distinct keys, element sizes 8,12,16,24 (direct and indirect), all lines ran, same at all tcc levels.

**Open.**  Nothing.

## `tcc_sort_insertion`

- hash: 1b621f270a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Insertion sorts [a,b) stably using swaps of adjacent elements.

**Needs.**
1. a <= b.

**Checked by.**
1. qsort lines 162 and 164 (a<n).

**Tried.**  Same as above.

**Open.**  Nothing.

## `tcc_qsort`

- hash: bd60be497c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sorts n elements stably, in place, by blocks of 20 insertion-sorted and SymMerge doubling; large elements are sorted through a pointer array and permuted once at the end.

**Needs.**
1. order malloc succeeds (tcc_malloc aborts on failure).
2. n*sizeof(void*) does not overflow.
3. Permutation cycles: order is a permutation of element addresses, so every cycle returns to home.
4. block*=2 does not overflow before exceeding n.
5. cmp is a consistent strict weak order.

**Checked by.**
1. tcc_malloc (libtcc.c) errors out on failure.
2. NOTHING (n is bounded by memory of the caller array, n*size already fits).
3. order built as distinct addresses on lines 155-156, only swapped.
4. NOTHING (n < 2^31 in practice on a 32-bit size_t; block <= n < SIZE_MAX/2 would be needed).
5. caller responsibility.

**Tried.**  Ran n up to 500 with element sizes 8,12,16,24 (24 uses the indirect path and cycle permutation), checked sortedness, stability and payload integrity: no difference at any tcc level.

**Open.**  Nothing.
