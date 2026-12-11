# source/machine/tccabi.c

## `tcc_abi_align_up_int`

- hash: c85c675cf1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rounds v up to a multiple of align.

**Needs.**  1. align is a power of two, at least 1.
2. v + align - 1 does not overflow int.

**Checked by.**  1. NOTHING in the function; callers pass constants 4/8, or arm_aapcs.c's align clamped to <= 8 (type alignment, a power of two).
2. NOTHING; sizes are far below INT_MAX in practice.

**Tried.**  Program out/many.c (stack args of size 7, 9 with alignment 8) agreed at all levels. Did not build a ~2 GB by-value struct for 2.

**Open.**  Align 0 from a type would give ~0 mask (v-1 & ~-1 = 0): not seen from callers.

## `tcc_abi_call_layout_ensure_capacity`

- hash: d906e54d3f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows the four parallel arrays of the layout to at least `needed` entries (doubling from 8) and zeroes the new tail.

**Needs.**  1. Null layout or needed <= 0 is a no-op.
2. Either all four arrays exist with enough capacity, or all are reallocated to the same new capacity.
3. needed doubling does not overflow int / size.
4. tcc_realloc does not return NULL (aborts on failure).

**Checked by.**  1. lines 24-27.
2. line 29 tests all four pointers; lines 37-42 reallocate all together; capacity set at 54.
3. NOTHING; needed is an argument count.
4. libtcc.c: tcc_realloc.

**Tried.**  out/many.c: 18+ args forced growth 0 -> 8 -> 16 -> 32, agreed at all levels. Lines 25-27 and 30-31 did not run (null layout; early return); both trivially right.

**Open.**  If capacity > 0 but one array were NULL, its realloc would leave uninitialised memory (the zero tail starts at old capacity only); no caller produces that state.

## `tcc_abi_call_layout_deinit`

- hash: 66d4706854
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the four arrays of the layout and zeroes the whole struct.

**Needs.**  1. Arrays were allocated by tcc_realloc (or NULL).
2. The layout is not used after, or only after re-init (zeroed, so re-use is safe).

**Checked by.**  1. tcc_abi_call_layout_ensure_capacity is the only allocator; params.c callers deinit stack layouts once.
2. memset line 69.

**Tried.**  out/many.c ran 11 of 12 lines; the null-layout return was not reached, trivially right.

**Open.**  Double deinit is safe (pointers zeroed); nothing open.
