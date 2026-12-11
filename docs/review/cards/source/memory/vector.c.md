# source/memory/vector.c

## `tcc_vector_load_data`

- hash: 2bcb5ecab7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the data pointer stored at the start of the owner (memcpy avoids aliasing/alignment issues).

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  out/a.c, b.c, c.c: same, 3 of 3 lines ran.

**Open.**  nothing.

## `tcc_vector_store_data`

- hash: 8063aeb30f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes the data pointer into the start of the owner.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  out/a.c, b.c, c.c: same, 3 of 3 lines ran.

**Open.**  nothing.

## `tcc_vector_cleanup_storage`

- hash: 3cd29a1740
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the owner's data pointer; does not null it or reset size/capacity.

**Needs.**  1. data is NULL or a tcc_malloc block. 2. the vector is not used again without re-init.

**Checked by.**  1. vector_init / only this file's realloc store data; scoped_vector is `{0}`-initialised (ssa.c:1376). 2. vector_cleanup macro re-inits (vector.h); shrink_to_fit stores NULL (line 151).

**Tried.**  out/a.c, b.c, c.c: same, 3 of 3 lines ran.

**Open.**  a scoped_vector that is never zero-initialised would free garbage; callers seen all use {0}.

## `tcc_vector_reserve_storage`

- hash: 5c08648733
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows storage to exactly requested_capacity elements, keeping contents; 0 ok, -1 on overflow or OOM with the vector unchanged.

**Needs.**  1. element_size != 0 (division). 2. requested*element_size does not overflow. 3. on failure the old block/capacity stay valid. 4. capacity is updated only after data is stored.

**Checked by.**  1. NOTHING in the function; every macro passes sizeof(*data) != 0. 2. line 40. 3. lines 43-46 (realloc failure leaves old block). 4. lines 47-48.

**Tried.**  out/a.c (struct by value/return, loops, a switch: the compiler's own vectors in ptr_local_fwd/ssa/sret_nrvo): same, 8 of 11 lines ran (not the overflow/OOM returns 38, 41, 45). Condition 1 (element_size 0) is untried: every macro passes sizeof of a complete type.

**Open.**  element_size 0 from a zero-size struct (GNU extension) would divide by zero; none seen in the tree.

## `tcc_vector_grow_storage`

- hash: df8c00c811
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Ensures capacity >= minimum_capacity, doubling (4 when empty) or taking minimum if larger.

**Needs.**  1. new_capacity >= minimum. 2. doubling does not overflow. 3. the reserve overflow check handles huge values.

**Checked by.**  1. lines 66-67. 2. line 65 (capacity > SIZE_MAX/2 falls back to minimum). 3. reserve line 40.

**Tried.**  out/a.c: same, 7 of 7 lines ran.

**Open.**  nothing.

## `tcc_vector_resize_storage`

- hash: 5ecc999814
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets size to requested_size, growing and zero-filling the new elements; shrinking keeps the block.

**Needs.**  1. size <= capacity before growth (old_size*element_size within the block). 2. after a successful grow, capacity >= requested_size. 3. on failure size unchanged. 4. data is reloaded after realloc.

**Checked by.**  1. invariant of the vector type, kept by every function here. 2. grow lines 57-68. 3. lines 77-79 return before line 83. 4. line 80 loads after the grow.

**Tried.**  out/a.c: same, 8 of 9 lines ran (not the failure return 78).

**Open.**  size > capacity set by a caller writing the fields directly is not guarded.

## `tcc_vector_push_back_storage`

- hash: 718a214cde
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one element copied from value; 0 ok, -1 on overflow or OOM.

**Needs.**  1. size+1 does not wrap. 2. data reloaded after growth. 3. value does not point into the vector (realloc would dangle).

**Checked by.**  1. line 92. 2. line 95. 3. vector.h: vector_push_back copies the value into a local _tcc_vector_value first; direct calls of the storage function with an interior pointer are unguarded.

**Tried.**  out/a.c: same, 6 of 7 lines ran (not the overflow/OOM return 93). 3: macro copy makes the interior-pointer case unreachable via the macro; no direct caller found by grep.

**Open.**  a direct tcc_vector_push_back_storage(.., &v.data[i]) with growth would read freed memory.

## `tcc_vector_pop_back_storage`

- hash: 584e33fec6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Removes the last element, optionally copying it to value; -1 if empty.

**Needs.**  1. size > 0. 2. value has room for element_size. 3. size-1 < capacity.

**Checked by.**  1. line 103. 2. caller. 3. vector invariant.

**Tried.**  Not run by any program: no caller in the tree (grep: neither vector_pop_back nor tcc_vector_pop_back_storage is used outside vector.c/vector.h).

**Open.**  const data_owner only reads the pointer: fine.

## `tcc_vector_insert_storage`

- hash: 7391620207
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Inserts value at index, shifting the tail up; -1 on bad index, overflow or OOM.

**Needs.**  1. index <= size. 2. size+1 does not wrap. 3. data reloaded after grow. 4. memmove length (size-index)*element_size within the block. 5. value not inside the vector.

**Checked by.**  1. line 118. 2. line 118. 3. line 122. 4. capacity >= size+1 by grow, line 119. 5. as in push_back: the macro copies the value to a local.

**Tried.**  Not run by any program: no caller in the tree (grep: neither vector_insert nor tcc_vector_insert_storage is used outside vector.c/vector.h).

**Open.**  same direct-call caveat as push_back.

## `tcc_vector_erase_storage`

- hash: 24e2831806
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Removes the element at index, shifting the tail down.

**Needs.**  1. index < size. 2. the memmove length (size-index-1)*element_size does not underflow.

**Checked by.**  1. line 133. 2. follows from 1.

**Tried.**  out/c.c (static functions with a local struct/array whose address is taken: sret_nrvo's param_nocapture word list drops words, sret_nrvo.c:723): same, 6 of 7 lines ran (not the bad-index return 134).

**Open.**  nothing.

## `tcc_vector_shrink_to_fit_storage`

- hash: 844fdc45e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reallocates the block to exactly size elements; size 0 frees it and nulls the owner.

**Needs.**  1. size <= *capacity (otherwise it would grow, leaving uninitialised elements). 2. size*element_size does not overflow. 3. on failure the old block is kept. 4. capacity updated only on success.

**Checked by.**  1. NOTHING in the function; the caller passes the vector's own size (vector_shrink_to_fit macro). 2. follows from 1. 3. lines 155-158. 4. line 160.

**Tried.**  Not run by any program: no caller in the tree (grep: neither vector_shrink_to_fit nor tcc_vector_shrink_to_fit_storage is used outside vector.c/vector.h).

**Open.**  size == 0 with capacity != 0 frees and stores NULL: consistent with vector_init.
