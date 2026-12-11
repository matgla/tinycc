# source/support/tcc-chained-hash.h

## `tcc_chained_hash_init`

- hash: 854a04ca6c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes and allocates the bucket, next and hashes arrays and resets the counters and the dirty range.

**Needs.**  1. bucket_count is a nonzero power of two (the mask is count-1).
2. entry_capacity covers every entry index later inserted.

**Checked by.**  1. caller: arm-thumb-gen.c: LITERAL_POOL_HASH_BUCKET_COUNT is the constant 512; rebuild only doubles it.
2. caller: arm-thumb-gen.c line 3305 passes literal_pool_size; arm-thumb-emit.c calls reserve before the pool grows.

**Tried.**  Read the callers; init only runs when buckets is NULL, so it never leaks an old table. tcc_mallocz zeroes everything. o1.c (verification: 1400 distinct 32-bit literals in one function, run twice): same, 11 of 11 lines ran.

**Open.**  Whether tcc_mallocz can fail with size 0 (entry_capacity 0); not reachable with the pool size used.

## `tcc_chained_hash_destroy`

- hash: ed9ca04d14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the three arrays and resets the struct to the empty state.

**Needs.**  1. The arrays came from init/reserve/rebuild (tcc_free of NULL is safe).

**Checked by.**  1. arm-thumb-gen.c: line 3534 is the only caller; it passes the global table.

**Tried.**  o1.c: same, 14 of 14 lines ran (arm_deinit at the end of the unit).

**Open.**  nothing

## `tcc_chained_hash_clear`

- hash: e685b07176
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Empties the table by zeroing only the buckets of entries inserted since the last clear, or memsets when the dirty range is wide.

**Needs.**  1. Every live entry index lies in [dirty_lo, dirty_hi].
2. hashes[e] & bucket_mask for those entries names the bucket that heads their chain (the mask at insert time and now agree, or rebuild re-chained them).
3. dirty_hi < entry_capacity.

**Checked by.**  1. tcc_chained_hash_insert_head lines 141-144 widen the range on every insert.
2. rebuild keeps hashes[] and re-chains all live entries by the new mask; stale entries only re-zero some bucket.
3. insert_head callers pass an index below the pool size, which reserve keeps <= entry_capacity.

**Tried.**  Read the code. A rebuild between inserts keeps the range valid. bucket_count of 1 gives bucket_count/2 == 0, so the memset path is taken. o1.c: same, 9 of 11 lines ran (not 62, buckets is set; not 71, no pool reached 256 entries between flushes).

**Open.**  The loop runs to dirty_hi == UINT32_MAX only if an index of that size is inserted: unreachable.

## `tcc_chained_hash_reserve`

- hash: 849b1e03eb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows next[] and hashes[] to the new capacity and zero-fills the added part.

**Needs.**  1. entry_capacity only grows.
2. The new size does not overflow 32 bits when multiplied by the element size.

**Checked by.**  1. line 80 returns when it is not larger.
2. NOTHING beyond pool sizes that are small powers of two doubled from a small start.

**Tried.**  Read; the pool never gets near 2^30 entries before memory runs out. o1.c: same, 7 of 8 lines ran.

**Open.**  tcc_realloc failure handling is inside tcc_realloc.

## `tcc_chained_hash_rebuild`

- hash: 97beee1d9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Re-chains every live entry into a new bucket array of the given size and frees the old one.

**Needs.**  1. bucket_count is a power of two.
2. Every live entry is reachable from some old bucket.
3. next[] and hashes[] cover every chained index.

**Checked by.**  1. caller insert_head passes bucket_count << 1 of a power of two.
2. insert_head chains every entry and clear empties the buckets of all dirty ones, so no stale chain is walked.
3. entry_capacity is kept by reserve.

**Tried.**  Read; the order inside a chain reverses, which only affects which duplicate is found first, not correctness. Not run by any program: it needs more than 2*512 = 1024 entries hashed between two clears, but every pool flush clears the table (arm-thumb-gen.c:3613, th_literal_pool_flushed) and the flush is forced by the literal reach (pool_bytes against a 956-byte span, see Open), so a live window holds well under 1024 entries; o1.c with 1400 distinct literals in one function did not reach line 147 (verification, 2026-12-10).

**Open.**  unreachable (rework 2026-12-10, claude-opus-5-5): the only caller is tcc_chained_hash_insert_head line 147, and the only table is literal_pool_hash (arm-thumb-gen.c:1476, inserted from th_literal_pool_find_or_allocate arm-thumb-emit.c:1904 for each distinct literal, initialized once with LITERAL_POOL_HASH_BUCKET_COUNT 512, arm-thumb-gen.c:3305), so it needs more than 1024 distinct literals hashed between two clears. hashed_count is reset by every clear: per function (arm-thumb-gen.c:3313), around the dry run (1792, 1822) and after every pool flush in both passes (th_literal_pool_flushed 3614, called at 3682 and 3861). The emitter flushes once th_pool_span_after() reaches THUMB_POOL_RANGE_LIMIT - THUMB_POOL_FLUSH_SLACK = 1020 - 64 bytes (arm-thumb-emit.c:479/501/521, arm-thumb-gen.c:3897; arm-thumb-gen.h:348/353), and that span counts 4 or 8 bytes per distinct entry (pool_bytes, arm-thumb-gen.c:3890), so a window holds at most about 240 distinct literals; the earlier 4 KB estimate was too generous. More than 1024 would need the flush itself to fail, a reach bug of its own. GAS-style `ldr rX, =expr` in inline asm places its literal inline (arm-thumb-asm.c:2547-2582), not in this table. Dry and real run entries never share one table: the clears at 1792 and 1822 separate them.

## `tcc_chained_hash_bucket_head`

- hash: 53bfd7f6b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the head slot of the chain for a hash.

**Needs.**  1. buckets is non-NULL.

**Checked by.**  1. caller: arm-thumb-gen.c: init runs before any lookup in the thumb gen setup.

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_chained_hash_slot_to_index`

- hash: 01e2e1463b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns slot - 1, the entry index.

**Needs.**  1. slot is nonzero.

**Checked by.**  1. callers: arm-thumb-gen.c line 1523 is inside while (slot).

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_chained_hash_next_slot`

- hash: 89953de0ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the next slot in the chain, or 0 for slot 0.

**Needs.**  1. next[] covers slot-1.

**Checked by.**  1. slot is a stored index+1 that insert_head wrote below entry_capacity.

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_chained_hash_entry_hash`

- hash: 5bf4c4987b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the stored full hash of an entry.

**Needs.**  1. entry_index < entry_capacity.

**Checked by.**  1. caller: arm-thumb-gen.c line 1524, index comes from a chain.

**Tried.**  o1.c (verification): same, all lines ran.

**Open.**  nothing

## `tcc_chained_hash_insert_head`

- hash: 45d3c03aa3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores hash and chain link for an entry, links it at the head of its bucket, widens the dirty range, and rebuilds when the load factor passes 2.

**Needs.**  1. entry_index < entry_capacity.
2. entry_index is not already chained (else the chain gets a cycle).
3. buckets is non-NULL.
4. rebuild is the only thing that needs to follow the count and keeps the dirty range valid.

**Checked by.**  1. arm-thumb-emit.c: tcc_chained_hash_reserve (lines 1836, 1852) grows the table with the pool before the insert at line 1904.
2. arm-thumb-gen.c: the pool count is reset only together with a clear (lines 1789-1798, 1822, 3296-3313, 3609-3614); the snapshot restore at 1576 rolls back the count without clearing, but the dry run uses a separate pool and the hash is cleared at 1792 and 1822 around it.
3. init at 3305 before any insert.
4. lines 141-147: the range is widened before the rebuild.

**Tried.**  o1.c (verification): same, 12 of 13 lines ran (not 147, the rebuild). Read the callers; the snapshot restore path is the one place a count rolls back without a visible clear, and the clear at 1822 follows it.

**Open.**  Whether the snapshot restore can lead to a reinsert of an index that is still chained without an intervening clear; I did not construct a program, as the hash is internal to the code generator and the judge only reaches it through ordinary programs.
