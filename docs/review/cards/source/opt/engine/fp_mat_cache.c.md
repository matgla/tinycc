# source/opt/engine/fp_mat_cache.c

## `tcc_opt_get_stats`

- hash: 5d0ab8506a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies the global opt_stats into *stats if non-NULL (trivial).
**Needs.**  none beyond the types
**Checked by.**  NULL test at l.25.
**Tried.**  nothing: no caller in the tree (only the declaration in source/opt/include/tccopt.h:54-55), so no program can run it (verifier).
**Open.**  nothing

## `tcc_opt_reset_stats`

- hash: 3c509efde8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes the global opt_stats (trivial).
**Needs.**  none beyond the types
**Checked by.**  n/a
**Tried.**  nothing: no caller in the tree (only the declaration in source/opt/include/tccopt.h:54-55), so no program can run it (verifier).
**Open.**  nothing

## `tcc_opt_fp_mat_cache_init`

- hash: f9cc9b6b6c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates the cache and its 8 entries if missing and marks all entries invalid (trivial).
**Needs.**  none beyond the types (valid flags all cleared; other fields are written before being read on record).
**Checked by.**  loop l.57-60.
**Tried.**  out/p2.c (verifier, -ffp-offset-cache, two local arrays): same, the function ran; out/p1.c also passes through it (hit, see the lookup).
**Open.**  nothing

## `tcc_opt_fp_mat_cache_clear`

- hash: 02a1fc2a30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks every entry invalid and resets count (trivial). access_count is kept, which is harmless since last_use only orders entries.
**Needs.**  none beyond the types
**Checked by.**  l.72-76.
**Tried.**  out/p2.c (verifier, -ffp-offset-cache, two local arrays): same, the function ran; out/p1.c also passes through it (hit, see the lookup).
**Open.**  It is called only at the start of codegen passes (codegen.c:4791, 7358, 7705), not at labels: see fp-offset-cache-never-invalidated.md.

## `tcc_opt_fp_mat_cache_free`

- hash: 4a7269531a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the entries and the cache struct and nulls the pointer (trivial).
**Needs.**  none beyond the types
**Checked by.**  NULL guards l.81, 86; pointer cleared l.95.
**Tried.**  out/p2.c (verifier, -ffp-offset-cache, two local arrays): same, the function ran; out/p1.c also passes through it (hit, see the lookup).
**Open.**  nothing

## `tcc_opt_fp_mat_cache_lookup`

- hash: 92d00efc6f
- status: draft
- report: fp-offset-cache-stale-register-after-join.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 and sets *phys_reg to the register of the first valid cache entry whose frame offset equals `offset` (bumping its LRU stamp), else 0. It does nothing when the option is off.

**Needs.**
1. ir, the cache and phys_reg are non-NULL (otherwise it returns 0 without reading them).
2. The cache is only consulted under -ffp-offset-cache.
3. Offset equality identifies the same address: the offset is final (fp_adjust_local_offset / param_frame_offset already applied) and the base register (R_FP vs R_SP) cannot change within the function.
4. A valid entry's register still holds base+offset at the lookup point: it was not written since the record, and every path reaching this point has it (no join from a path where it differs).
5. The entries array exists and capacity matches it (init ran before the lookup).
6. The cache is emptied when the codegen state it describes is gone (new codegen pass, new function).
7. A hit register is only used by the caller if it is callee-saved (caller's job).

**Checked by.**
1. fp_mat_cache.c:100.
2. fp_mat_cache.c:103.
3. arm-thumb-emit.c: tcc_machine_addr_of_stack_slot (~2348): the key is the adjusted frame_offset. The base is fixed per function by need_frame_pointer, but nothing in the lookup checks it.
4. NOTHING. Known bug: fp-offset-cache-stale-register-after-join.md. invalidate_reg has no caller, and clear is not called at labels or joins.
5. fp_mat_cache.c:100 (the cache pointer is non-NULL only after init allocated the entries) and the loop bound `capacity`.
6. codegen.c:4798, 7365, 7712 (clear before each pass). Init resets the cache per ir.
7. arm-thumb-emit.c:2350 (R4..R11 test on the hit).

**Tried.**
- Verifier (claude-opus-5-5, 2026-12-11): out/m1.c (`// flags: -ffp-offset-cache`, addresses of locals passed straight to calls): missed, the addresses go to r0 and the lookup runs only for r4-r11. out/m2.c (`int *p = k ? a : b;` then `int *q = k ? b : a;`, both live across calls): hit at -O1/-O2/-Os (want 879, got 1794 for f(0,6)): `add r5, sp, #16` is recorded on the k!=0 path only, and q's `&a` on the k==0 path becomes `mov r4, r5` while r5 holds `sp` (b). Without the flag the output is right. Known: fp-offset-cache-stale-register-after-join.md.
- 4 (Sonnet): no program run. The open report already covers the missing condition, and the lookup itself is correct given its contract. The same condition fails on a straight-line path too: record() for offset B in a register that already holds offset A leaves A's entry valid. That is the same missing invalidate_reg, so I did not reproduce it.
- 3: read only; I did not run a program with need_frame_pointer toggled mid-function, which cannot happen.

**Open.**
- Weak: one program (m2.c) ran the lookup, and it hit the known join bug. Only the lookup was reviewed. The correctness of the cache lives in record/invalidate/clear and in their callers, which have no invalidation hooks.
- Not examined: whether the access_count wrap (uint32) or the LRU choice in record can matter. They affect only performance, not correctness.

## `tcc_opt_fp_mat_cache_record`

- hash: f43127319f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records (offset, reg) in the cache: updates an existing entry, else takes the first free slot, else evicts the least recently used one.
**Needs.**
1. A victim slot is always found when the cache is full.
2. A stale entry for the same offset is replaced, not duplicated.
3. The register really holds fp+offset (the caller's job).
**Checked by.**
1. The strict `<` test against oldest = access_count (l.148, 157): access_count was just incremented so every last_use is smaller; slot is never -1 unless capacity is 0 (init sets 8).
2. l.138-143.
3. arm-thumb-emit.c:2374/2400 record after emitting the add/sub.
**Tried.**  Read; uint32 wraparound of access_count needs 4G calls. out/p1.c reaches it (the entry for `add r4, sp, #160` that the hit reuses, verifier disassembly).
**Open.**  Entries for the same register under another offset stay valid after a re-record (a second offset for rN is not killed): same family as the bug in lookup.

## `tcc_opt_fp_mat_cache_invalidate_reg`

- hash: c640c8f68c
- status: draft
- report: fp-offset-cache-never-invalidated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks invalid all entries held in the given register.
**Needs.**
1. It is called whenever a register in the cache is overwritten.
**Checked by.**
1. NOTHING: no caller outside fp_cache_shim.c.
**Tried.**  out/p1.c (hit at -O1 with -ffp-offset-cache) shows the effect of its missing callers; the function itself cannot run: its only caller is the shim tcc_ir_opt_fp_cache_invalidate_reg (fp_cache_shim.c:48), which nothing calls (verifier).
**Open.**  The function itself is correct; the missing piece is its callers.
