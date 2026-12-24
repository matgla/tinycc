# source/memory/unique_ptr.c

## `tcc_unique_ptr_load`

- hash: 00b58dc6b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the pointer stored in the owner slot (memcpy, so alignment-safe).

**Needs.**  none beyond the types (owner must point to a readable pointer-sized slot).

**Checked by.**  trivial; callers pass a slot.

**Tried.**  Ran at -O0..-O2 via a judge program: same.

**Open.**  nothing

## `tcc_unique_ptr_store`

- hash: eb0273cd88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes value into the owner slot via memcpy.

**Needs.**  none beyond the types (owner writable, pointer-sized).

**Checked by.**  trivial.

**Tried.**  Ran via judge program: same.

**Open.**  nothing

## `tcc_unique_ptr_release`

- hash: 4f8b7e0da4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the owned pointer and leaves NULL in the slot, giving up ownership.

**Needs.**  1. owner is a valid slot.
2. The value is read before NULL is stored (order).

**Checked by.**  1. caller contract (NOTHING checked; a NULL owner would crash, by contract).
2. line 32 load precedes line 34 store.

**Tried.**  1: NULL owner not tried; contract of the API, internal helper-style use.

**Open.**  nothing

## `tcc_unique_ptr_reset`

- hash: cc7bb642fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Replaces the owned pointer with value and frees the previous one, unless it is the same pointer.

**Needs.**  1. Same pointer must not be freed (else the new owner dangles).
2. The slot holds the new value before the old one is freed.
3. Old value is NULL or a tcc_malloc'd block (tcc_free(NULL) fine).

**Checked by.**  1. line 42 compares old_value == value and returns.
2. line 46 store precedes line 47 free.
3. caller contract (NOTHING).

**Tried.**  3: freeing a non-heap pointer is a caller error; not tried. The judge program did not reach reset (2 lines of function not run); by reading, no path misorders.

**Open.**  unreachable: its only callers are the unique_ptr_reset macro uses in tcc_allocate_hash_table / tcc_free_hash_table (source/obj/tccyaff.c:58-59, 81-82), called only from tcc_output_yaff (tccyaff.c:1958, 1963; tcc_free_hash_table also via the scoped_yaff_hash_table cleanup, tccyaff.h:42), which tccelf_output.c:231 calls only for output_format YAFF; the judge refuses YAFF output by design (it links ELF). Judged by reading only.

## `tcc_unique_ptr_move`

- hash: 8f3993d16c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Transfers ownership from source slot to destination slot, freeing destination's previous pointer; source ends NULL.

**Needs.**  1. destination == source must not clear the pointer (release then reset would otherwise leak/lose it).
2. If both slots hold the same pointer, no double free.
3. Slots do not partially overlap.

**Checked by.**  1. line 54 early return.
2. release nulls source (line 58), then reset sees old_value == value (line 42 of reset) and skips free, so no double free; value is then in destination.
3. NOTHING (caller contract; partial overlap of two pointer slots is not meaningful).

**Tried.**  2: reasoned through; destination holding same pointer as source ends with destination = value, source NULL, no free. Fine.

**Open.**  unreachable: dead code; tcc_unique_ptr_move and the unique_ptr_move macro (memory/include/memory/unique_ptr.h:21) have no caller in source/ (grep: only its definition, unique_ptr.c:50, and the header).

## `tcc_unique_ptr_cleanup`

- hash: d88bd7f668
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the owned pointer and leaves the slot NULL.

**Needs.**  1. Slot is NULLed so a second cleanup is a no-op.
2. tcc_free(NULL) is safe.

**Checked by.**  1. release (line 64) stores NULL before the free.
2. tcc_free -> reallocator(ptr,0); free(NULL) semantics assumed by the standard allocator (libtcc.c:824), not read in detail.

**Tried.**  Ran via judge program: same.

**Open.**  reallocator(NULL,0) behaviour for custom allocators not checked.
