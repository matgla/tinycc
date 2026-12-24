## `read16le`

- hash: 9f85ee3f30
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Reads a little-endian `uint16_t` from two bytes at `p`.

**Needs.**
1. none beyond the types (`p` points to at least 2 readable bytes).

**Checked by.**  1. Callers (`read32le`, `function.c:1839`) pass valid 2-byte buffers.

**Tried.**  Judged `out/p4_runtime_check.c` (`same`, 2/2 lines covered).

**Open.**  nothing.

## `write16le`

- hash: 1fec01e73d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Writes `x` in little-endian order to two bytes at `p`.

**Needs.**
1. none beyond the types (`p` points to at least 2 writable bytes).

**Checked by.**  1. Callers (`write32le`, `arm-link.c`, `function.c`) pass valid 2-byte buffers.

**Tried.**  Judged `out/p4_runtime_check.c` (`same`, 4/4 lines covered).

**Open.**  nothing.

## `read32le`

- hash: 9d99cee33d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Reads a little-endian `uint32_t` from four bytes at `p` via two `read16le` calls.

**Needs.**
1. none beyond the types (`p` points to at least 4 readable bytes).

**Checked by.**  1. Callers (`arm-link.c`, etc.) pass valid 4-byte buffers.

**Tried.**  Judged `out/p4_runtime_check.c` (`same`, 2/2 lines covered).

**Open.**  nothing.

## `write32le`

- hash: 83ad7f26a3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Writes `x` in little-endian order to four bytes at `p` via two `write16le` calls.

**Needs.**
1. none beyond the types (`p` points to at least 4 writable bytes).

**Checked by.**  1. Callers (`arm-link.c`, etc.) pass valid 4-byte buffers.

**Tried.**  Judged `out/p4_runtime_check.c` (`same`, 4/4 lines covered).

**Open.**  nothing.

## `read64le`

- hash: 66aab04c0d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Decodes and returns the 64-bit unsigned little-endian integer at `p` (`read32le(p) | (uint64_t)read32le(p + 4) << 32`).

**Needs.**
1. `p` is non-null and points to at least 8 readable bytes.

**Checked by.**
1. NOTHING inside `read64le` (all callers pass >= 8-byte targets: `source/include/tcc.h:4874` `dwarf_read_8` checks `(ln) + 7 < (end)`, `x86_64-link.c:192, 196, 259` pass 64-bit relocation slots, `tccdbg.c:3791` passes an 8-byte DWARF entry, `function.c:1841` checks `f->size == 8`, and `vector.c:113` / `simd.c:392, 425` pass 8-byte vector constants).

**Tried.** `out/t1.c`, `out/t2.c`, `out/t3.c` (`x86_64-tcc` `-O0`, `-O1`, `-O2`, `-Os` with `-g`, `-fPIC`, `-fno-pie`, packed pointer relocations, and `v2di` vectors): 2/2 lines ran (`same`).

**Open.** Nothing.

## `add32le`

- hash: 42e048c6d9
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Adds signed 32-bit `x` to the little-endian 32-bit word at `p` (with uint32_t wraparound) and writes the result back in little-endian byte order.

**Needs.**
1. `p` is non-NULL and points to at least 4 writable bytes of a 32-bit little-endian field (not a 64-bit, 16-bit, or split instruction field).
2. Modular 32-bit unsigned addition (`read32le(p) + (uint32_t)x`) is intended by the caller.

**Checked by.**
1. Callers supply section/buffer pointers for 32-bit fields (`arm-link.c: relocate`, `tccelf_reloc.c`, `tccelf.c: apply_reloc_patches` / `apply_patches_to_buffer` guard `offset + 4 <= size`, `tccdbg.c`, `function.c` `f->size == 4` / default); byte-wise `read32le`/`write32le` allows unaligned `p`. NOTHING inside `add32le`.
2. `tcchelpers.c:39` (`read32le(p)` returns `uint32_t`, so `read32le(p) + x` uses unsigned 32-bit arithmetic).

**Tried.**  `t1_add32_write64.c` (global pointer + offset, `-g` DWARF, positive label-diff fixup) and `t6_vector_neg_reloc.c` (negative pointer offset, negative label-diff fixup); 3 of 3 lines ran, `same`.

**Open.**  `x86-64-pie-32bit-reloc-written-as-8-byte-relative.md` is an open report in `x86_64-link.c` (outside `add32le` and not run on this ARMv8-M target).

## `write64le`

- hash: 00d4f80c86
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Writes the 64-bit unsigned value `x` as 8 bytes in little-endian order starting at `p`.

**Needs.**
1. `p` is non-NULL and points to at least 8 writable bytes.
2. The target field is an 8-byte little-endian value.

**Checked by.**
1. Callers allocate/bound-check 8 bytes (`tccelf_layout.c: fill_got_entry` reserves `PTR_SIZE`, `tccdbg.c` `dwarf_data8` calls `section_ptr_add(s, 8)`, `initializer.c` checks `size == 8` / `complex_size == 8` / `rel_off + size <= const_init_size`, `vector.c: write_vec_const_elem` `elem_size == 8`, `function.c` `f->size == 8`); byte-wise `write16le` allows unaligned `p`. NOTHING inside `write64le`.
2. `tcchelpers.c:49-50` (`write32le(p, x)` and `write32le(p + 4, x >> 32)`).

**Tried.**  `t1_add32_write64.c` (static 64-bit integers, `double`, `_Complex int`, 64-bit vector, `-g` DWARF), `t5_write64_all.c` (local `const_init` 64-bit array, vector fold, `0x80000000` / `0xffffffffffffffff` / `0x8000000100000000`), and `t6_vector_neg_reloc.c` (packed unaligned `uint64_t`/`double`); 4 of 4 lines ran, `same`.

**Open.**  Nothing.

## `tcc_is_64bit_operand`

- hash: b0dfbcc341
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `sv` is non-NULL and `(sv->type.t & VT_BTYPE)` is `VT_LLONG`, `VT_DOUBLE`, or `VT_LDOUBLE`, and 0 otherwise.

**Needs.**
1. `sv` is NULL or points to a valid `SValue` whose `type.t & VT_BTYPE` is the scalar value type.
2. Composite/derived types reusing `VT_LLONG`/`VT_DOUBLE` in `VT_BTYPE` (`VT_COMPLEX`, `VT_VECTOR`, `VT_ARRAY`, `VT_PTR`) are not passed as 64-bit scalar operands.
3. `VT_LDOUBLE` is 64 bits on callers relying on this predicate (`LDOUBLE_SIZE == 8` on ARM).
4. Callers (`softfloat.c:68`, `float.c:125`, `arm-thumb-call.c:5756-5757`) agree on mixed-width conversions (`CVT_ITOF`, `CVT_FTOI`).

**Checked by.**
1. `tcchelpers.c:56-66` checks `sv == NULL` and masks `sv->type.t & VT_BTYPE`.
2. `source/ir/gen/put.c:213` excludes `VT_COMPLEX` before `ir_put_soft_call_fpu_if_needed`; `float.c:125` (`FCMP`) only receives scalar FP operands. NOTHING inside `tcc_is_64bit_operand`.
3. On ARM `long double` is `VT_DOUBLE | VT_LONG` (`LDOUBLE_SIZE == 8`); `x86_64` sets all `has_f*`/`has_d*` bits in `x86_64_sse2_fpu_config` so `softfloat.c` returns 0. NOTHING inside `tcc_is_64bit_operand`.
4. All ARM FPU configs leave `has_itof`/`has_ftoi`/`has_itod`/`has_dtoi` at 0, so `softfloat.c` always emits a softcall and `arm-thumb-call.c: tcc_get_abi_softcall_name` inspects `src1_size` and `dest_64bit` independently; `float.c:125` matches `softfloat.c:68` for `FCMP`.

**Tried.**  `t2_64bit_fp_soft.c` (soft-float `float`/`double`/`long double` ops, NaN compares, `fmin`/`fmax`, int/`long long` conversions), `t3_64bit_fp_hard.c` (`-mfloat-abi=hard -mfpu=fpv5-sp-d16`), `t4_64bit_edge.c` (`_BitInt(64)`/`_BitInt(37)` conversions, `_Complex`, mixed FP compares), and `t6_vector_neg_reloc.c` (`double` `vector_size(16)`); 8 of 8 lines ran in `t2`, `t3`, `t4`, `same`.

**Open.**  Nothing (latent: if an ARM FPU config sets `has_itod`/`has_dtoi`, `softfloat.c:68` ORing `src1` and `dest` would treat `(float)ll` and `(long long)f` as `is64bit == 1`).
