# source/ir/stack.c

## `tcc_ir_hash_u32`

- hash: 283c71b9e6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a 32-bit integer mix of x.

**Needs.**  none beyond the types

**Checked by.**  n/a

## `tcc_ir_stack_layout_offset_hash_lookup_index`

- hash: b1d7e67257
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the slot index stored for OFFSET in the open-addressing table, or -1.

**Needs.**
1. offset_hash_size is a power of two (mask = size-1)
2. the probe terminates (an INT32_MIN cell exists or the loop is bounded)
3. offset is not INT32_MIN (the empty marker)

**Checked by.**
1. sizes come from ensure_capacity (16<<k) or size<<1 from 16; stack.c:116-118,155
2. load factor <=0.5 (stack.c:117); the loop is bounded by size (stack.c:52) and returns -1
3. NOTHING (a frame offset of INT32_MIN is not plausible)

**Tried.**  3: not run; by_offset falls back to a linear scan (stack.c:383), so a miss is safe; build would create a duplicate slot only for that offset.

**Open.**  nothing

## `tcc_ir_stack_layout_offset_hash_rebuild`

- hash: db8650ea6c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces the offset hash with a new table of NEW_SIZE rebuilt from layout->slots[0..slot_count).

**Needs.**
1. new_size is a power of two, > slot_count
2. slots[0..slot_count) are initialised
3. old tables freed once, no leak
4. the fill loop terminates (a free cell exists)

**Checked by.**
1. callers: ensure_capacity (16<<k, stack.c:116-122), insert grow (size<<1, stack.c:155)
2. insert is called after the slot is written (stack.c:339-345)
3. stack.c:99-105
4. load <=0.5 from ensure_capacity; in the grow path the size doubles

**Tried.**  none: no unchecked condition.

**Open.**  nothing

## `tcc_ir_stack_layout_offset_hash_ensure_capacity`

- hash: 1017a9361c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Grows the offset hash to a power of two >= 2*needed_slots, minimum 16.

**Needs.**
1. needed_slots*2 does not overflow
2. the result is a power of two

**Checked by.**
1. needed_slots is a count of stack-backed intervals (stack.c:281)
2. target starts at 16 and only shifts left (stack.c:116-118)

**Tried.**  none.

**Open.**  nothing

## `tcc_ir_stack_layout_offset_hash_insert`

- hash: 7ffe2252ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores offset -> slot_index in the hash, growing the table if full.

**Needs.**
1. the table has room, or is grown
2. the slot exists in slots[] when a rebuild runs
3. the same offset updates in place

**Checked by.**
1. stack.c:142 bounded probe; stack.c:155 grow and retry
2. build writes the slot (stack.c:339-343) before insert (stack.c:345)
3. stack.c:145 key == offset

**Tried.**  none; the grow path is practically unreachable at load factor 0.5.

**Open.**  nothing

## `tcc_ir_stack_layout_ensure_capacity`

- hash: 539e0636e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Grows layout->slots to at least needed_slots entries (doubling).

**Needs.**
1. capacity is positive so doubling ends
2. a failed realloc does not lose the block

**Checked by.**
1. INIT_CAPACITY is a positive constant (stack.c:183)
2. tcc_realloc aborts on OOM

**Tried.**  none.

**Open.**  nothing

## `stack_vreg_slot_cmp`

- hash: faeb190298
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Orders notes by vreg, then by build sequence.

**Needs.**  none beyond the types

**Checked by.**  n/a

## `stack_vreg_slot_note`

- hash: 4336cc0b68
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a (vreg, slot, seq) note when the vreg has a live interval.

**Needs.**
1. vreg_slots has room for vreg_slot_count+1 entries
2. vreg_slots is allocated

**Checked by.**
1. capacity is estimated_slots (stack.c:283) = number of intervals with stack_location != 0; the build loop notes at most once per such interval (stack.c:301, 347)
2. allocated at stack.c:283 before the loop

**Tried.**  none.

**Open.**  nothing

## `stack_vreg_slots_finish`

- hash: 48d6f94577
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sorts notes by (vreg, seq) and compacts to the last note of each vreg, setting vreg_slot_count.

**Needs.**
1. notes are ordered by vreg afterwards
2. the write index w <= i
3. the last note of each vreg wins

**Checked by.**
1. tcc_qsort with the comparator (stack.c:224)
2. w increments only inside the loop at index i (stack.c:229)
3. stack.c:227 skips an entry when the next has the same vreg; seq sorts ascending

**Tried.**  none.

**Open.**  nothing

## `tcc_ir_stack_layout_reset`

- hash: 45d9c0fd20
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Empties the layout (slots, notes, hash keys) without freeing storage.

**Needs.**
1. every hash key is INT32_MIN afterwards
2. no stale notes are visible

**Checked by.**
1. stack.c:240-244
2. vreg_slot_count = 0 (stack.c:239)

**Tried.**  none.

**Open.**  nothing

## `tcc_ir_stack_slot_by_vreg`

- hash: 00157191ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Looks up a vreg's slot by binary search on the sorted notes.

**Needs.**
1. vreg_slots is sorted by vreg and unique
2. the slot index is in range
3. the layout was rebuilt after the last allocation change

**Checked by.**
1. stack_vreg_slots_finish (stack.c:349)
2. stack.c:365
3. NOTHING in this function; the caller sl_forward.c:1253 runs after regalloc

**Tried.**  3: no program run; no path seen that changes allocation after tcc_ir_stack_build without a rebuild.

**Open.**  nothing

## `tcc_ir_stack_slot_by_offset`

- hash: d0a69cbed2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the slot at frame_offset via the hash, with a linear fallback.

**Needs.**
1. the returned slot has offset == frame_offset
2. a hash miss does not hide an existing slot

**Checked by.**
1. hash hit is index-checked against slot_count (stack.c:380); the key equals offset (stack.c:57)
2. linear scan at stack.c:383

**Tried.**  out/s2.c (verification: a loop reading an address-taken local, which LICM's licm_slot_addr_escapes resolves through ir_opt_stack_slot_range_for_offset, alias.c:43) ran 6 of 10 lines (hash hit path): same.

**Open.**  The linear fallback (385-386) not reached.

## `tcc_ir_stack_slot_by_index`

- hash: fc77c928a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns slot IDX or NULL when out of range.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none: no program can run it, the compiler never calls it (only tests/unit/arm/armv8m/test_ir_stack.c does; verification grep of source/).

**Open.**  Not run by any program (dead in the compiler).

## `tcc_ir_stack_slot_count`

- hash: b813909cd6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the number of slots, 0 for NULL.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  none: no program can run it, the compiler never calls it (only tests/unit/arm/armv8m/test_ir_stack.c does; verification grep of source/).

**Open.**  Not run by any program (dead in the compiler).

## `tcc_ir_stack_reg_assign`

- hash: 927acb629f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes a vreg's allocation: spilled markers when offset != 0, else r0/r1, plus the offset.

**Needs.**
1. an interval exists for the vreg
2. the 64-bit high word is marked spilled when the low word is
3. offset is stored

**Checked by.**
1. stack.c:410
2. stack.c:415-419
3. stack.c:426

**Tried.**  none.

**Open.**  nothing

## `tcc_ir_stack_build`

- hash: d258845885
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Rebuilds `ir->stack_layout` (`slots`, `offset_hash_*`, and sorted `vreg_slots`) from all intervals in `ir->ls.intervals[0..ir->ls.next_interval_index-1]` with `stack_location != 0`.

**Needs.**
1. `ir` is non-NULL.
2. `ir->ls.next_interval_index > 0` and at least one interval has `stack_location != 0`.
3. No stack-backed interval has `stack_location == INT32_MIN` (the empty-slot sentinel in `offset_hash_keys`).
4. `layout->slots`, `layout->offset_hash_*`, and `layout->vreg_slots` have capacity for up to `estimated_slots` entries.
5. `slot->size` and `slot->alignment` cover the interval's full width (including `_Complex` types and any interval reusing `existing_idx >= 0`).
6. No consumer reads `ir->stack_layout` before `tcc_ir_stack_build` runs, or relies on `slot->size` for `_Complex` / shared slots afterwards.

**Checked by.**
1. `source/ir/stack.c:253` (`if (!ir) return;`).
2. `source/ir/stack.c:264-276` (`n <= 0` and `estimated_slots == 0` early returns).
3. NOTHING (implicit: frame offsets are small relative offsets, never `INT32_MIN`).
4. `source/ir/stack.c:280-283` (`tcc_ir_stack_layout_ensure_capacity`, `tcc_ir_stack_layout_offset_hash_ensure_capacity`, and `tcc_malloc` of `estimated_slots` `TCCStackVregSlot` entries).
5. NOTHING (`source/ir/stack.c:307-317` maps only `LS_REG_TYPE_LLONG`/`DOUBLE`/`DOUBLE_SOFT` to 8 and defaults to `RA_GPR_SLOT`; `source/ir/stack.c:295-303` skips widening `slot->size` on `existing_idx >= 0`).
6. `source/backend/generators/regalloc.c:1143` (`compute_stack_layout` calls `tcc_ir_build_stack_layout` after all optimizations; no post-RA pass or codegen reads `ir->stack_layout`, and pre-RA callers `sl_forward.c:1253` and `licm.c:990`/`alias.c:43` see `slot_count == 0`).

**Tried.**  `t01_spills_mix.c`, `t03_ubsan_llong_addrtaken.c`, `t05_slot_reuse_empty.c`, `t07_spill_pool_reuse.c`, `t09_complex_spill_and_ternary_addr.c`, `t10_hardfloat_spills.c`: all judged `same`, covering 58 of 60 lines across the suite (only line 254 `!ir` and line 300 `slot->vreg == -1` did not run, as `slot->vreg` is always initialized from `ls_it->vreg >= 0`).

**Open.**  `slot->size` / `slot->alignment` under-sizing for `LS_REG_TYPE_COMPLEX_*` and un-widened `existing_idx >= 0` slots are latent if a post-RA pass ever queries `ir->stack_layout`.

## `tcc_ir_build_stack_layout`

- hash: 499deb8e61
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Legacy wrapper that calls `tcc_ir_stack_build(ir)`.

**Needs.**  None beyond the types (forwards to `tcc_ir_stack_build`).

**Checked by.**  `source/ir/stack.c:537` calls `tcc_ir_stack_build(ir)`.

**Tried.**  `t01_spills_mix.c` (and all other judged tests): 3 of 3 lines ran, `same`.

**Open.**  Nothing.

## `tcc_ir_assign_physical_register`

- hash: 8787ddbe1e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Legacy wrapper that calls `tcc_ir_stack_reg_assign(ir, vreg, offset, r0, r1)`.

**Needs.**  None beyond the types (`ir` non-NULL when `vreg` has an interval; front-end callers such as `ubsan.c:191` that call it before `tcc_ir_set_llong_type` rely on `compute_stack_layout` overwriting `allocation` after register allocation).

**Checked by.**  `source/ir/stack.c:543` calls `tcc_ir_stack_reg_assign(ir, vreg, offset, r0, r1)`; `source/backend/generators/regalloc.c:1136` reassigns `allocation` for all allocated intervals.

**Tried.**  `t01_spills_mix.c`, `t03_ubsan_llong_addrtaken.c`: 3 of 3 lines ran, `same`.

**Open.**  Nothing.
