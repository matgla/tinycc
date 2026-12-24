# source/obj/tccelf.c

## `tccelf_new`

- hash: 742a46f5f5
- status: draft
- report: pragma-option-b-crashes-on-static-data.md, pragma-option-g-crashes-in-tcc-debug-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Creates the section 0 slot, the standard sections, the symbol tables and, per option, the debug, eh_frame and bounds sections.

**Needs.**
1. Every feature that later code uses (do_debug, do_bounds_check) is decided before this runs.
2. unwind_tables only stays set for ELF output.

**Checked by.**
1. NOTHING: options set later by `#pragma comment(option, "-g")` / `"-b"` find no sections (open reports).
2. line 71-72.

**Tried.**  a1.c (-ffunction-sections, -fdata-sections) same, 16 of 18 lines ran; a2.c (-g pragma) segfaults at tcc -O0, the known report. unwind_tables defaults to 1, so a pragma can only switch it off: no missing section.

**Open.**  Not looked at: PE path (not this target).

## `should_defer_section`

- hash: 35c3b98699
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for names starting `.debug_` or `.stab`, else 0.

**Needs.**  none beyond the types

**Checked by.**  n/a, trivial.

**Tried.**  nothing, trivial.

**Open.**  nothing.

## `free_deferred_chunks`

- hash: 1296ce066d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the chunk list of a section and nulls head and tail.

**Needs.**
1. The list is not used afterwards; lazy/has_deferred_chunks are reset by the caller.

**Checked by.**
1. tccelf.c: section_materialize line 587-588 (lazy=0), 604-606, tccelf_output.c 673-679 reset them; section_free is the last use.

**Tried.**  a1 ran all 8 lines, same.

**Open.**  has_deferred_chunks is left 1 at line 587, but every reader tests lazy first.

## `deferred_path`

- hash: 22819ceefe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a stable copy of path, reusing the last one if equal; NULL for NULL.

**Needs.**
1. The returned pointer lives as long as the state.
2. deferred_chunks_read compares paths by pointer: equal runs share a pointer, otherwise it only reopens.

**Checked by.**
1. dynarray of strdup copies, freed with the state.
2. pointer inequality only costs an open; correct.

**Tried.**  Reading only; line 132 (NULL) not run.

**Open.**  Chunk with NULL path would make deferred_chunks_read read fd -1 and report 'short read from (null)'; callers pass current_filename, never NULL for files.

## `section_add_deferred`

- hash: 94a4857752
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a chunk (path, offset, size, dest offset) to the section's list and marks it lazy.

**Needs.**
1. offsets and sizes fit 32 bits (cast to uint32_t).
2. dest_off + size within the section data later allocated.

**Checked by.**
1. NOTHING: a >4 GiB object truncates silently.
2. caller tccelf_load.c reserves data_offset += size.

**Tried.**  Not tried: a 4 GiB debug section is not buildable here; the host-side object reader limits Elf sizes.

**Open.**  Truncation of file_off/size not reproduced.

## `deferred_chunks_read`

- hash: 1a0ab44b76
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reads each chunk from its file into dest + dest_offset, then frees the list; -1 with an error if open or read fails.

**Needs.**
1. dest has room for dest_offset + size of every chunk.
2. *fd_path always names the file *fd is open on.
3. File content has at least size bytes at file_offset.

**Checked by.**
1. NOTHING here: callers spill_read_piece (memset p->size) and tccelf_output.c line 1170 size the buffer by the section.
2. line 174-179; on a failed open fd=-1 and fd_path is set, the error return is taken at once.
3. line 184.

**Tried.**  a1 ran 16 of 18 lines (not the two error returns), same.

**Open.**  Chunk offsets inside a piece relative to piece base not checked.

## `lazy_rels_count`

- hash: 21630d52c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sums the relocation counts of a section's lazy records.

**Needs.**  none beyond the types

**Checked by.**  n/a, trivial.

**Tried.**  nothing, trivial.

**Open.**  nothing.

## `lazy_rels_free`

- hash: e9ba416872
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the lazy relocation record list and nulls it.

**Needs.**  none beyond the types

**Checked by.**  n/a, trivial.

**Tried.**  nothing, trivial.

**Open.**  nothing.

## `spill_read_piece`

- hash: aa22bc9ff2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Fills dest with piece k: from the file if written, else zeros + in-memory data + deferred chunks.

**Needs.**
1. dest holds p->size bytes.
2. data_size <= size.
3. After a successful call the chunks are gone, so the piece must then be kept in the buffer or written.

**Checked by.**
1. spill_buffer(size) in section_spill_ptr; tmp of p->size in spill_fill_to.
2. NOTHING.
3. section_spill_ptr sets cur=k; spill_fill_to writes j.

**Tried.**  a1 ran 9 of 13 lines, same; lines 315-318 (rewritten piece) not reached.

**Open.**  Piece with data_size > size not constructible from a C source.

## `spill_write`

- hash: b17934e5c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Writes size bytes at offset `at` and advances written_end; -1 on a short write.

**Needs.**
1. fd is open.
2. A short write is an error.

**Checked by.**
1. callers call spill_open first.
2. line 335.

**Tried.**  a1 ran 6 of 7, same.

**Open.**  Nothing.

## `spill_buffer`

- hash: 32554fa61e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes sp->buf at least size bytes, discarding its content.

**Needs.**
1. buf is not in use (cur < 0) when it grows.
2. malloc succeeds (tcc_malloc aborts).

**Checked by.**
1. section_spill_ptr calls it after the flush.
2. libtcc.c: tcc_malloc.

**Tried.**  Ran 6 of 6.

**Open.**  Nothing.

## `spill_fill_to`

- hash: 8800f4ef12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes every unwritten piece before k and zero gaps so the file is contiguous up to piece k's base.

**Needs.**
1. Written pieces form a prefix, so written_end <= base of the first unwritten piece.
2. Pieces are sorted and do not overlap.
3. tmp holds p->size.

**Checked by.**
1. spill_write is only reached through this function and flush, in order.
2. NOTHING here: built by coalesce_split_sections (other file).
3. line 363.

**Tried.**  a1 ran 21 of 24 lines (not the error returns), same.

**Open.**  Overlapping pieces not constructible.

## `spill_open`

- hash: 64d873477f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Creates and opens the spill file once, unlinking it on unix.

**Needs.**
1. open once.
2. path writable.

**Checked by.**
1. line 393.
2. line 396-397.

**Tried.**  a1 ran 7 of 8, same.

**Open.**  yasos branch not looked at.

## `section_spill_flush`

- hash: fcb2e13573
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes the buffered piece back into the file in order and drops its memory copy.

**Needs.**
1. cur piece's buffer is complete.
2. All pieces before it are written first.
3. cur is cleared even on failure.

**Checked by.**
1. section_spill_ptr line 450-452.
2. spill_fill_to line 415.
3. line 414.

**Tried.**  a1 ran 11 of 12, same.

**Open.**  Nothing.

## `section_spill_ptr`

- hash: 76dc007a76
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Returns a pointer to the bytes at section offset off, loading the piece that holds it, or NULL with an error.

**Needs.**
1. off in a gap or past the last piece below data_base gives the error.
2. The returned pointer is valid for the access the caller makes (4 bytes may straddle the piece end).
3. Buffer is flushed before it is reused.
4. sp is non-NULL when off < data_base.

**Checked by.**
1. line 444.
2. NOTHING here: caller relocate_section.
3. line 433.
4. NOTHING here: caller relocate_section.

**Tried.**  a1 ran 17 of 22 lines, same; not the error return 446.

**Open.**  A relocation crossing a piece's end not built; relies on a relocation lying in its function.

## `section_spill_write`

- hash: 1839535cd8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Copies a spilled section's first `size` bytes to f: file part up to data_base (gap zero-filled), then the in-memory tail from s->data, then zeros.

**Needs.**
1. spill file open, in-memory piece flushed, all pieces written (lines 463).
2. file content up to data_base is contiguous and complete (gap fill 466-472).
3. s->data holds data_offset-data_base bytes beyond data_base, indexed from 0.
4. size <= what the caller meant (output.c passes min(sh_size,data_offset); yaff passes sh_size, zeros pad).
5. fwrite results are not needed for correctness (errors surface elsewhere).

**Checked by.**
1. line 463 (every failure returns -1; flush/fill order is right).
2. lines 466-472 and 473-485 (read to `end`, short read is an error, 481).
3. tccelf_output.c: coalesce_split_sections (data_base = data_offset, section_reserve_exact); line 486 guards data_offset > end.
4. lines 474, 479, 486-495 clamp to size; zero tail at 494.
5. NOTHING (fwrite/fputc results ignored; a full disk gives a short output without an error).

**Tried.**  Single-file programs (out/a.c, out/b.c: 400 functions with alignment gaps, function-pointer table) ran 17 of 30 lines, all "same": text is one piece, no veneers, so 480-482, 488-492 do not run.

**Open.**  Veneer tail (486-493) and the error paths are not reachable from the one-file judge; a multi-object link or a text >16 MB would be needed. Item 5 (ignored fwrite) not tried.

## `section_spill_free`

- hash: 4184942a86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Closes and unlinks the spill file and frees pieces, chunks, written flags, buffer and path of the section's spill.

**Needs.**
1. every owned allocation is freed once; piece data freed only if not already freed (flush/fill NULL it).
2. file is closed and unlinked unless already unlinked.
3. s->spill reset.

**Checked by.**
1. 505-527: spill_fill_to/flush set p->data=NULL after freeing; deferred_chunks_read sets chunks=NULL. The first piece's data is the old text buffer, which text_section->data no longer references (output.c 1180s).
2. 515-520.
3. 528.

**Tried.**  free_section path ran at -O0..-O2 on every program (19 of 22 lines); no double free seen under the judge.

**Open.**  Lines 510-511 (a never-read piece with chunks) and 519 (YasOS unlink) did not run.

## `section_ensure_loaded`

- hash: 234d61bf7b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Materialises a lazy section before its data is used, or drops its deferred chunks if the section is empty.

**Needs.**
1. data_offset==0 means GC'd or genuinely empty, so chunks are not needed.
2. otherwise lazy && !materialized implies section_materialize gives full data.

**Checked by.**
1. line 599 (a lazy section that has data_offset 0 but chunks of size 0 loses nothing).
2. 610-611 delegating to section_materialize. Note the chunks branch tests has_deferred_chunks, while free_deferred_chunks clears only deferred_head/tail, so has_deferred_chunks is cleared here (606) but not in section_materialize.

**Tried.**  out/a.c, b.c ran the line 599 path; out/c.c (// flags: -g, lazy debug sections of the linked objects) ran 6 of 9 lines incl. 610-611 materialisation: same.

**Open.**  Whether has_deferred_chunks being left set after section_materialize can matter (it is only read here, after lazy is cleared).

## `sort_patches_by_offset`

- hash: 3e2704c28f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Insertion-sorts the parallel patch offset/value arrays by offset.

**Needs.**
1. aux and both arrays non-NULL when n>0.
2. offsets and values are moved together.
3. equal offsets are fine in any order (values are added).

**Checked by.**
1. caller line 725 tests SECTION_NB_PATCHES>0 (macro covers aux).
2. lines 631-632, 635-636.
3. add32le is commutative.

**Tried.**  out/c.c (// flags: -g: the linked runtime objects' .debug_* sections are lazy and get patches) ran 12 of 15 lines, same; the swap (631-633) did not run (patches arrived sorted).

**Open.**  Quadratic for many patches; not a correctness problem. int i/j vs int n fine.

## `apply_reloc_patches`

- hash: 13865dc0e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds every recorded patch value into the section data buffer.

**Needs.**
1. offset+4 <= size must not wrap (offset is uint32_t).
2. data covers `size` bytes.
3. patches whose offset+4 > size are silently dropped, which is only right if no such patch exists.

**Checked by.**
1. NOTHING: `offset + 4` is uint32_t arithmetic, so offset >= 0xFFFFFFFC wraps to a small number, passes the test and add32le writes ~4 GB past data. Offsets come from r_offset of an object file.
2. caller 583 passes data_offset.
3. NOTHING.

**Tried.**  Not run (out/c.c with -g streams the patched debug sections instead): its only caller is section_materialize of a section with patches, i.e. a lazy debug section materialised for YAFF output (tccyaff.c:1644); the judge links ELF. A wrapping offset needs a corrupt object besides.

**Open.**  unreachable: patches are added only for lazy DWARF sections (obj/tccelf_reloc.c:153-173); the ELF writer streams those through apply_patches_to_buffer (section_write_streaming, obj/tccelf_output.c:154/195) and never materializes them; the section_materialize callers in the ELF link (arm-link.c:889 GOT, tccelf_output.c:1218/1222 YAFF-only errname/rodata, tccelf.c:611 section_ensure_loaded from tccelf_reloc.c:147-150 for non-DWARF/rel/symtab) never hit a patched section, so only YAFF output (tccyaff.c:1644) reaches it, which the judge refuses. Only malformed input is exposed; no valid program reaches it. A real wrap needs a 4 GB-offset relocation.

## `apply_patches_to_buffer`

- hash: 11c000558a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Applies the sorted patches whose offsets lie in [buf_start, buf_end) to the buffer and advances patch_idx past them.

**Needs.**
1. patches sorted by offset (sort_patches_by_offset ran).
2. a patch is fully inside the buffer, else it is lost: i advances even when buf_offset+4 > buf_size.
3. patches with offset < buf_start are skipped (already passed).
4. buf_offset+4 does not wrap.

**Checked by.**
1. caller 725-727 sorts first; the from_data path at 751 has the same sort.
2. patch_safe_prefix at 751 and 786-792 shortens the buffer. When it returns n for cut==0 (patch begins at buf_start but fewer than 4 bytes remain, e.g. chunk or data_allocated ends mid-word), the patch is consumed unapplied at 669: NOTHING.
3. by the sort.
4. buf_offset is bounded by buf_size (<=1024).

**Tried.**  out/c.c (// flags: -g) ran all 13 lines, same. The cut==0 drop (item 2) was not constructed.

**Open.**  Item 2: a patch straddling the end of a chunk (chunk size not a multiple of 4 followed by another chunk, or data_allocated boundary) is dropped in the cut==0 case. Needs an object with a relocation across a chunk end; not buildable from the judge.

## `patch_safe_prefix`

- hash: 6b75b5fcdf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns how many bytes of the n-byte buffer can be written without cutting a pending 4-byte patch in half.

**Needs.**
1. patches sorted.
2. a patch starting before buf_start and ending inside is already handled (applied earlier).
3. cut==0 case returns n (patch is then lost by apply_patches_to_buffer).
4. buf_start+n and offset+4 do not wrap.

**Checked by.**
1. sort at 727.
2. condition offset >= buf_start at 692.
3. NOTHING: comment says 'give up'; the patch is dropped.
4. NOTHING for offset near 2^32.

**Tried.**  out/c.c (// flags: -g) ran all 8 lines, same; the give-up case not constructed.

**Open.**  The give-up case: when n < 4 on entry and the patch begins at buf_start.

## `free_lazy_objfile`

- hash: 2a11ea93d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Frees a LazyObjectFile and its arrays and names, but not the fd.

**Needs.**
1. every owner freed; sections[i].name for i < nb_sections only.
2. obj->fd is closed by someone (it was dup'd by this file's loader).

**Checked by.**
1. nb_sections is set after the mallocz of sections (line 967), so the fail path before it has NULL sections: ok.
2. closed in tcc_load_referenced_sections (1281). NOTHING on the fail path at 1044 or when tcc_delete runs before loading (error), where the dup'd fd leaks.

**Tried.**  Not run: s1->gc_sections_aggressive has no setter in source/ (only read), so no lazy object file is ever made.

**Open.**  unreachable (dead code): callers tcc_free_lazy_objfiles loop (obj/tccelf.c:871) and tcc_load_object_file_lazy error path (tccelf.c:1044); s1->gc_sections_aggressive has no setter in source/ (driver/libtcc.c:3466 spells -Wl,--gc-sections-aggressive as plain gc_sections = 1), so tcc_load_object_file_lazy (obj/tccelf_load.c:396) never runs and nb_lazy_objfiles stays 0. fd leak on the 'only one symtab' error path and on early error exits; only a leak, no program.

## `tcc_free_lazy_objfiles`

- hash: 5f207146da
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees all lazy object files and resets the array.

**Needs.**
1. each entry freed once.
2. array pointer and count reset so a later call is a no-op.

**Checked by.**
1. loop 871-874.
2. 875-877; called after tcc_load_referenced_sections in output.c 1338 and again from tcc_delete: second call returns at 868.

**Tried.**  Ran only the early return (3 of 8 lines).

**Open.**  nothing

## `section_is_mandatory`

- hash: 2ff69271f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Tells whether a section name is one that GC must always keep.

**Needs.**
1. a name in the list is never dropped; a name not in the list may be dropped by aggressive GC if unreferenced.

**Checked by.**
1. strcmp/strncmp tests 884-897. Note: `.init_array`/`.fini_array` use prefix 11 so `.init_arrayX` matches; `.rodata.*` covered; `.ARM.exidx`, `.note.*`, `.tdata`, `.ctors`/`.dtors`, `.eh_frame` are not: with aggressive GC they are only kept when referenced by a symbol.

**Tried.**  Not run: called only from the lazy-object loader (tccelf.c:994), dead while gc_sections_aggressive has no setter.

**Open.**  unreachable (dead code): only caller tcc_load_object_file_lazy (obj/tccelf.c:994); s1->gc_sections_aggressive has no setter in source/ (driver/libtcc.c:3466 spells -Wl,--gc-sections-aggressive as plain gc_sections = 1), so tcc_load_object_file_lazy (obj/tccelf_load.c:396) never runs and nb_lazy_objfiles stays 0. Whether .ctors/.ARM.exidx/.eh_frame being droppable is intended; not tried (no object-link judge path).

## `tcc_gc_mark_phase`

- hash: 0e0bca97a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Marks every section reachable from _start, main and the entry symbol through relocations, to a fixpoint.

**Needs.**
1. only runs with aggressive GC and lazy objects.
2. a section referenced through a section symbol or a named symbol is marked.
3. relocation tables read in full; indices bounded.
4. rel_sh->sh_size is the real size (load_data does not check short reads).

**Checked by.**
1. 1118.
2. 1154-1163 mark via st_shndx, root via mark_symbol_recursive (names).
3. 1155 and 1158 bound sym_idx and shndx.
4. NOTHING: load_data ignores full_read's result, so a truncated object gives uninitialised heap in rel[r].

**Tried.**  Not run: returns at 1118 unless gc_sections_aggressive, which nothing sets; its caller (tccelf_output.c:1336) is guarded by the same flag.

**Open.**  unreachable (dead code): only caller obj/tccelf_output.c:1336 inside if (s1->gc_sections_aggressive); s1->gc_sections_aggressive has no setter in source/ (driver/libtcc.c:3466 spells -Wl,--gc-sections-aggressive as plain gc_sections = 1), so tcc_load_object_file_lazy (obj/tccelf_load.c:396) never runs and nb_lazy_objfiles stays 0. Roots are only _start, main and the entry name; anything else kept alive solely by non-mandatory sections (e.g. .ARM.exidx) is dropped, which may be intended.

## `free_section`

- hash: dcade8a89a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees a section's deferred chunks, spill, lazy rels, patches, aux and data (unless the link arena owns it).

**Needs.**
1. data_bias undone before freeing data.
2. arena-owned data not freed.
3. free_deferred_chunks, spill free do not reference freed memory (spill pieces may own the old text buffer).
4. s itself is not freed here.

**Checked by.**
1. 1303-1308.
2. 1309.
3. order 1295-1298: spill pieces own their data separately; text_section->data was set NULL when spilled.
4. callers 1333/1352 manage the Section.

**Tried.**  Ran on every judge program at all levels (15 of 18 lines): no crash, no leak report from the sanitizer-free tcc run.

**Open.**  Lines 1306-1307 (data_bias set at free time) did not run.

## `tccelf_delete`

- hash: dda4a6e06f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees every section, the section hash, undef-symbol list, private sections, link arena, sym-attr chunks and symbol versions of the state, and resets the counters.

**Needs.**
1. A section or Section struct that lies in the link arena is not passed to tcc_free (only its non-arena parts are freed).
2. Every section is freed once: no pointer appears both in sections[] and priv_sections[].
3. free_section runs while s->s1 and the arena are still valid (arena is freed after the section loops).
4. Nothing reads s1->symtab and the other cached section pointers afterwards (only symtab_section is cleared).

**Checked by.**
1. 1334-1335, 1353-1354 null the arena-owned entries before dynarray_reset; free_section:1309 skips arena data.
2. NOTHING by a test here; sections are added to either list by new_section only (not re-read).
3. order of lines 1331-1359: arena freed at 1357 after both loops.
4. libtcc.c: tcc_delete, which frees the rest of the state right after.

**Tried.**  Point 2: a linking program with weak, static, extern and undefined symbols ran 32 of 36 lines under the judge (same); the arena branches 1323-1324, 1335, 1354 were not reached. No double free seen.

**Open.**  Arena-owned-section paths (1335, 1354) did not run; sym_versions loop (ELF_OBJ_ONLY off) not run.

## `tccelf_begin_file`

- hash: 22d8dc2840
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records each section's current data_offset in sh_offset and moves the symtab hash into `reloc`, so symbols are not hashed while compiling.

**Needs.**
1. s1->symtab exists (non-NULL).

**Checked by.**
1. libtcc.c: tcc_compile creates it in tccelf_new, before this call; the pragma-option reports show the pattern of state missing with options, none for symtab.

**Tried.**  The judged program ran all 6 lines; same.

**Open.**  Nothing.

## `tccelf_end_file`

- hash: 7bade5a857
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Re-inserts this unit's symbols into the hashed symtab (UNDEF locals become global; in -c output the type becomes NOTYPE), renumbers the unit's relocations, and adds the unit's section growth to total_output.

**Needs.**
1. Deferred names are in strtab before they are read (1394).
2. Every relocation of this unit refers to an index in [first_sym, first_sym+nb_syms) or below first_sym (update_relocs: tr[] size nb_syms).
3. set_elf_sym's rewriting of strtab in place never overwrites a name not yet read, and never reallocs it (data_offset reset at 1398).
4. nb_sections >= 5 at line 1430 (text, data, bss, ...).
5. tr is allocated for nb_syms (zero is fine: mallocz(0)).

**Checked by.**
1. 1394 elf_names_materialize.
2. update_relocs:1004 skips indices below first_sym; the upper bound is NOTHING here (the compiler emits only indices it has put).
3. design comment in elfsym.c:457-461; names are written at or behind their read position.
4. sections 1-4 are created by tccelf_new.
5. tcc_mallocz handles size 0.

**Tried.**  A program with static, global, weak, extern-undefined and forward-declared functions, a libc call and a block-scope extern: ran 27 of 27 lines; hosts and tcc agree (same). Point 3 and 2's upper bound were not attacked further.

**Open.**  Asm-defined symbols with a reloc to symbol 0, and multiple-file units (several -c inputs with first_sym > 1) were not run.

## `lazy_rels_read`

- hash: fe9a17b8f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Returns a malloc'd array of all of section s's relocations re-read from the object files they stayed in, symbols remapped to the final symtab and offsets shifted into s; NULL with an error reported on failure.

**Needs.**
1. The returned block holds exactly lazy_rels_count(s) entries and no read or write goes past it.
2. Each file is opened from the path that recorded it, and the read starts at the recorded offset.
3. Every lseek/open/read succeeded and returned the full count; otherwise NULL and an error.
4. Each relocation's symbol index is inside the object's symbol table (< nb_syms) before it indexes remap.
5. remap exists (it is filled in after the object is loaded) before it is dereferenced.
6. A remapped symbol of 0 is accepted only for relocation types that have no symbol (R_ARM_V4BX).
7. r_offset is moved by the object's offset in the section, with no overflow.
8. fd is closed on every path and rels is freed on failure.
9. The sum of the counts fits in int and in the allocation size (n * sizeof).

**Checked by.**
1. 234/237: n = lazy_rels_count(s), the same list is walked (tccelf.c:207); nothing changes the list between.
2. 242-247, 254: path pointer compare, reopens on a change; file_offset is set at tccelf_load.c:517.
3. 248-251 open, 255 full_read; lseek (254) is NOTHING (result unchecked, but a bad seek makes the read short or wrong data, not caught).
4. 264.
5. 255 (`!lr->remap` becomes "short read", misleading message but safe).
6. 267-273.
7. 280; no overflow check, offsets come from section sizes (tccelf_load.c: sm_table offset).
8. 283-290.
9. NOTHING (lazy_rels_count sums uint32 into int; 237 multiplies int by sizeof; a crafted object would need > 2^28 relocations).

**Tried.**
- 9: not tried, needs a multi-GB object.
- lseek unchecked: not tried, needs a file that shrinks after the load; the judge cannot make that.
- out/a1.c (static table, three calls) and out/a2.c (-ffunction-sections, gc-sections): both "same", 25 of 40 lines ran; the normal path works.

**Open.**  Lines 245, 250-251, 257-258, 265, 269, 275-277, 286-290 (every error path) never ran: the judge builds one C file and cannot corrupt an object or an archive. Only two programs, so the multi-object and archive-member paths (path changes, archive offsets) were not exercised; the judge's single file may not even create more than one LazyRels per section. Weak: the code hardly ran beyond the happy path.

## `section_materialize`

- hash: d36139ca1a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Loads all deferred disk chunks of a lazy section into `sec->data`, applies any pending relocation patches, frees the deferred chunk list, and marks the section materialized.

**Needs.**
1. Returns immediately when `!sec->lazy || sec->materialized`.
2. `sec->data` is allocated for `sec->data_offset` bytes (preserving any existing prefix) with `sec->data_base == 0` before reading chunks at `sec->data + c->dest_offset`.
3. Each unmaterialized chunk is read from `c->source_path` at `c->file_offset` for `c->size` bytes into `sec->data + c->dest_offset`.
4. Pending relocation patches are applied after loading all chunks, then chunk metadata is freed and `sec->lazy = 0; sec->materialized = 1`.

**Checked by.**
1. `source/obj/tccelf.c:539-540`.
2. `source/obj/tccelf.c:543-547` (`section_realloc`; deferred sections exclude `SHT_NOBITS` per `tccelf_load.c:621` and never set `data_base != 0`, which is only set on spilled `.text` at `tccelf_output.c:1192`).
3. `source/obj/tccelf.c:551-577` (`open`/`lseek`/`full_read`; `open` failure at `560-564` and short read at `567-570` log to `stderr` and leave zeroes without aborting).
4. `source/obj/tccelf.c:580-591` (`apply_reloc_patches` bounds-checks `offset + 4 <= size` at `tccelf.c:647`; `sec->has_deferred_chunks` is left unchanged while `deferred_head`/`deferred_tail` are cleared).

**Tried.**  `out/t03_dbg.c` (`// flags: -g`), `out/t05_dbg_gc.c` (`-g -ffunction-sections -Wl,--gc-sections`), `out/t06_dbg_ubsan_ssp.c` (`-g -fsanitize=undefined -fsanitize=bounds -fstack-protector-strong`), `out/t07_tcov_all.c` (`-ftest-coverage -g`), and `out/t09_dbg_large.c` (`-g` with large structs/arrays): all `same`, covering 16 of 22 lines (not hit: `540`, `556`, I/O error paths `562-563, 569`, and `583` `apply_reloc_patches`).

**Open.**  Line `583` (`apply_reloc_patches`) only runs when a DWARF section in `[dwlo, dwhi)` collects patches in `relocate_section` and is later materialized (e.g. YAFF debug output); single-file ELF judge links materialize non-`[dwlo, dwhi)` debug sections without patches and stream `[dwlo, dwhi)` sections via `section_write_streaming`.

## `section_write_streaming`

- hash: 850cee0241
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Streams a lazy section's deferred disk chunks, in-memory prefix/gaps, and sorted 4-byte relocation patches directly to `f` without materializing the whole section in memory.

**Needs.**
1. Falls back to `fwrite(sec->data, 1, sec->data_offset, f)` when `!sec->lazy || sec->materialized`.
2. Sorts relocation patches by offset so `patch_safe_prefix` and `apply_patches_to_buffer` advance monotonically.
3. For any gap before a chunk (`c->dest_offset > output_pos`), writes bytes covered by `sec->data` (with patches applied) and zero-fills any remaining gap.
4. Streams each chunk in `<= 1024`-byte reads from `c->source_path` at `c->file_offset`, using `patch_safe_prefix` and `lseek` rewind so no 4-byte patch is split across buffer boundaries, then applies patches in `[buf_start, buf_end)`.
5. Writes any trailing bytes up to `sec->sh_size` after the last chunk (including any `sec->data` written after the last chunk, or trailing zero padding).

**Checked by.**
1. `source/obj/tccelf.c:714-722` (`tccelf_output.c:151, 192` already check `s->lazy && !s->materialized`).
2. `source/obj/tccelf.c:725-728` (`sort_patches_by_offset`).
3. `source/obj/tccelf.c:735-770` (`sec->data` up to `data_allocated` with patches at `741-759`, then zero-fill at `762-768`).
4. `source/obj/tccelf.c:772-818` (`787` uses raw `read` instead of `full_read`; `open`/`read` error paths at `775-776` and `789-790` skip/break and leave `output_pos` out of sync while still returning `0`).
5. NOTHING for trailing `sec->data`: `source/obj/tccelf.c:822-833` unconditionally zero-fills `sec->sh_size - output_pos` without checking `sec->data` (unlike `741-759`), which would drop bytes if an `.S`/`.c` file appended to a lazy section after an `.o` chunk in one `tcc` run.

**Tried.**  `out/t03_dbg.c`, `out/t05_dbg_gc.c`, `out/t06_dbg_ubsan_ssp.c`, `out/t07_tcov_all.c`, and `out/t09_dbg_large.c` (`// flags: -g` variants): all `same`, covering 50 of 67 lines (not hit: `717-721` fallback, `764-767` zero-gap after `from_data`, `775-776` / `789-790` I/O errors, `824-831` trailing `sh_size` pad).

**Open.**  The trailing `sec->data` vs zero-fill discrepancy (`822-833`) is only reachable when in-memory data is appended after a deferred `.o` chunk in the same `TCCState`, not from single-file `DIR/judge` compiles.
