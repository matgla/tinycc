# source/obj/tccyaff.c

## `yaff_import_lib_has`

- hash: 3b4e9b8ede
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  1 if `name` is in the lib's hash chain (bucket h%nbucket, then chain), else 0.

**Needs.**
1. nbucket != 0, chain index nbucket+i inside the hash array.
2. bucket/chain values below nsyms before lookup[] is read (corrupt-chain guard).
3. lookup[i]+bias+name stays in `names` and ends in a NUL.
4. h is tcc_yaff_hash(name), the writer's hash.

**Checked by.**
1. line 402. Also yaff_lib_read_exports: nbucket>0, nchain>=nsyms.
2. line 406; i<nsyms<=nchain keeps nbucket+i in bounds.
3. yaff_lib_read_exports: lookup[i]+hdr<=region_size and the NUL at region[region_size]; yaff_import_lib_build: ordered moves keep each NUL, unordered keeps bias=hdr.
4. tcc_yaff_import_set_has: line 592.

**Tried.**  Read the ordered (names moved down, bias 0) and unordered (bias hdr) paths against the walk: every access is bounded. Wide and narrow hash read the same values. No program reaches it: the judge compiles C programs and cannot make a corrupt .so. (opus verify: the claim that no program reaches the import set is wrong for the build, out/c1.c builds it; this lookup itself did not run.)

**Open.**  unreachable: only caller chain is tcc_yaff_import_set_has (source/obj/tccyaff.c:594) <- thumb_callee_assumed_local (source/backend/arch/arm/thumb/arm-thumb-call.c:2273) <- thumb_callee_needs_local_call_marker (2280) / thumb_sym_in_this_module (2341), each gated on text_and_data_separation (YasOS PIC data model, set only by the YasOS target default or -mpic-data-is-text-relative, source/driver/libtcc.c:2711, 5155; cleared by the judge's -fno-pic, libtcc.c:5053); refused by design. Not run against a real lib*.so: a program cannot feed the judge a hand-made YAFF.

## `yaff_import_lib_same`

- hash: 707958a0af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if two boiled-down libs have identical tables, so the second can be dropped from the union.

**Needs.**
1. Equal counts, width and bias, so the memcmp sizes are valid for both.
2. a->lookup/hash/names hold at least nsyms*2, hash_bytes and names_len bytes.
3. Equal compared bytes imply equal lookup results.

**Checked by.**
1. lines 417-418 compare every size field before the memcmp calls (&& short-circuit).
2. yaff_import_lib_build: lookup is nsyms entries; hash is (nbucket+nchain) entries of the stated width; names is >= names_len (ordered: realloc to w; unordered: region_size+1 >= w).
3. The lookup, hash, bias and names up to names_len decide every has() answer; unordered mode also compares header bytes, which only costs a missed dedup.

**Tried.**  Read only. A false 'same' would need different lookup results behind equal compared bytes; none found. out/c1.c (opus verify): a 32-byte struct copy asks tcc_yaff_libtcc1_has for __tcc_wcopy_8 (arm-thumb-call.c:899), which builds the import set from the library paths' .so files and libtcc1.a: same at every level, 6 of 6 lines.

**Open.**  Missing dedup in unordered mode is harmless (extra copy).

## `yaff_import_lib_build`

- hash: da7a431900
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Converts a YaffLib into a YaffImportLib in place: compacts names when entries are ordered, narrows the hash to u16 when possible, and takes over the buffers.

**Needs.**
1. Compacting only when entries are in index order and do not overlap, so a name only moves down and never over an unmoved one.
2. lookup[i] fits u16 after compaction.
3. Hash entries narrowed only if all fit u16; wide hash shifted over the 2-word header.
4. names_len covers every name's NUL; names is that big.
5. n>0 and lookup[i]+hdr<=region_size (from the reader).

**Checked by.**
1. lines 435-437 (strict ordering by the previous name's length, strlen of an unterminated name runs on and fails the test); memmove lines 444 with w <= source by induction.
2. w <= lookup[i] <= 0xFFFF, line 445.
3. lines 467-482.
4. line 443 includes the NUL; unordered path end <= region_size+1 (lines 455-457); realloc w or 1.
5. yaff_lib_read_exports lines 287, 312.

**Tried.**  Checked the memmove order (dest range ends below the next source), n==1, unterminated final name (NUL at region[region_size]), hash wide/narrow ownership (lib->hash freed or moved, lib fields NULLed). out/c1.c (opus verify): a 32-byte struct copy asks tcc_yaff_libtcc1_has for __tcc_wcopy_8 (arm-thumb-call.c:899), which builds the import set from the library paths' .so files and libtcc1.a: same at every level, 33 of 42 lines (not: 437, 453-459, 469, 481-482).

**Open.**  The ordered test never compares lookup[0] with 0: harmless, it only means the first name may move down.

## `yaff_import_lib_free`

- hash: e8655f6497
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the three tables of an import lib.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/c1.c (opus verify): a 32-byte struct copy asks tcc_yaff_libtcc1_has for __tcc_wcopy_8 (arm-thumb-call.c:899), which builds the import set from the library paths' .so files and libtcc1.a: same at every level, 5 of 5 lines.

**Open.**  nothing.

## `yaff_import_set_add`

- hash: 725a92f0c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads one lib*.so's export tables, boils them down, adds them to the import set unless an identical lib is already there.

**Needs.**
1. A failed read leaves nothing in the set and no leak.
2. A duplicate is freed, not added.
3. nb_import_libs_read counts libs that parsed, including duplicates.

**Checked by.**
1. lines 506,525: yaff_lib_read_exports memsets lib, partial buffers freed by yaff_lib_free; fd closed at 527.
2. lines 513-517.
3. line 523.

**Tried.**  A .so that fails to parse is skipped silently; the others still make the set 'known', so an import of the skipped lib is classed local. Missing direction: the linker catches it with R_ARM_YASOS_LOCAL_CALL (see helper comment), so a link error, not a miscompile. out/c1.c (opus verify): a 32-byte struct copy asks tcc_yaff_libtcc1_has for __tcc_wcopy_8 (arm-thumb-call.c:899), which builds the import set from the library paths' .so files and libtcc1.a: same at every level, 17 of 18 lines (not: 502).

**Open.**  A short read of the 4-byte-aligned header on a truncated file: full_read size check on line 503.

## `yaff_import_set_build`

- hash: 07d3ca4426
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Scans the library paths for lib*.so and libtcc1.a/FP archives to fill the import set; state 1 if any lib read, else 2.

**Needs.**
1. state set to 2 first so a failure falls back to -1.
2. File name shape lib*.so, length >= 7.
3. Path buffer large enough or truncated harmlessly.
4. libtcc1/FP archive found once (first dir wins).

**Checked by.**
1. line 532, 580-581.
2. line 550.
3. snprintf bounds sizeof(path); a truncated path opens another file or none.
4. lines 557, 568.

**Tried.**  Read the loop. Not reentrant, but callees do not call back. out/c1.c (opus verify): a 32-byte struct copy asks tcc_yaff_libtcc1_has for __tcc_wcopy_8 (arm-thumb-call.c:899), which builds the import set from the library paths' .so files and libtcc1.a: same at every level, 25 of 25 lines.

**Open.**  The first libtcc1.a is the one used, not the one the link will find first if the order of -L differs: not checked.

## `tcc_yaff_import_set_has`

- hash: 17dcddbcfb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  1 if a shared lib exports name and no libtcc1/FP archive supplies it, 0 if not, -1 when the import set is unknown.

**Needs.**
1. Callers treat -1 as unknown, not as true or false.
2. A name in libtcc1 or the FP archive is local unless -nodefaultlibs.

**Checked by.**
1. thumb_callee_assumed_local (arm-thumb-call.c:2273) tests `== 0`, so -1 is not local (safe).
2. lines 601-606.

**Tried.**  Read only.

**Open.**  unreachable: callers: thumb_callee_assumed_local (source/backend/arch/arm/thumb/arm-thumb-call.c:2273) <- thumb_callee_needs_local_call_marker (2280) / thumb_sym_in_this_module (2341), each gated on text_and_data_separation (YasOS PIC data model, set only by the YasOS target default or -mpic-data-is-text-relative, source/driver/libtcc.c:2711, 5155; cleared by the judge's -fno-pic, libtcc.c:5053); refused by design. Other callers of the -1 result were not all read.

## `tcc_yaff_libtcc1_has`

- hash: 3f7ce28aa8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if libtcc1.a defines name and -nodefaultlibs is off.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/c1.c (opus verify): a 32-byte struct copy asks tcc_yaff_libtcc1_has for __tcc_wcopy_8 (arm-thumb-call.c:899), which builds the import set from the library paths' .so files and libtcc1.a: same at every level, 4 of 4 lines.

**Open.**  nothing.

## `tcc_yaff_import_set_free`

- hash: 2eb66d7db2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the import set and resets it to state 0 so it can be rebuilt.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/b1.c (opus verify): every link frees the (empty) set: same, 12 of 13 lines.

**Open.**  nothing.

## `tcc_yaff_libs_free`

- hash: 4bc0c48af7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the yaff_libs array and its tables.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  out/b1.c (opus verify): runs at the end of every link: same, 6 of 9 lines (639-641, a non-empty list, not reached).

**Open.**  nothing.

## `tcc_yaff_data_region_offset`

- hash: 4f24a3fcfe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  address minus the rodata base.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed.

**Tried.**  nothing; trivial.

**Open.**  unreachable: YAFF writer only: tcc_output_yaff (source/obj/tccyaff.c:1722) <- tccelf_output.c:231 under output_format YAFF; YAFF output is refused by the judge by design (it links ELF for QEMU) (callers tccyaff.c:757-1252, all inside the writer). nothing.

## `tcc_yaff_write_rodata_anchor`

- hash: d4d8a2dd3a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Writes the 8-byte local reloc for the rodata anchor GOT slot when share_rodata is on; returns the number of relocs written (1 or 0).

**Needs.**
1. Only emitted when share_rodata and a GOT exist.
2. The word layout matches the entries written by the R_RELATIVE loop.

**Checked by.**
1. line 682.
2. NOTHING checked here; the reader of the table is in the loader, not in the tree.

**Tried.**  Read only.

**Open.**  unreachable: YAFF writer only: tcc_output_yaff (source/obj/tccyaff.c:1722) <- tccelf_output.c:231 under output_format YAFF; YAFF output is refused by the judge by design (it links ELF for QEMU) (callers tccyaff.c:715, 802). The word encoding was not compared with the loader.

## `tcc_yaff_write_imported_symbols`

- hash: ce70436f33
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Writes the imported symbol table (a null entry, then each undefined dynsym), returns the count including the null entry.

**Needs.**
1. Same filter and order as the lookup pass.
2. Each name padded with tcc_yaff_align, the empty name 4 bytes.
3. offset field is 29 bits.

**Checked by.**
1. line 1186 equals line 1300 of the lookup pass; the lookup pass is capped by the count.
2. line 1202; the null name is 4 fixed bytes (1177-1180) and the lookup starts at 8 (line 1293), equal while alignment is 4 (line 1856).
3. NOTHING: sym->st_value > 29 bits is truncated by the bitfield; an undefined symbol's st_value is 0 in normal links.

**Tried.**  Read.

**Open.**  unreachable: YAFF writer only: tcc_output_yaff (source/obj/tccyaff.c:1722) <- tccelf_output.c:231 under output_format YAFF; YAFF output is refused by the judge by design (it links ELF for QEMU) (caller tccyaff.c:1953). 3: not run.

## `tcc_yaff_write_imported_symbols_lookup`

- hash: 1ccdff33bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: reports

**Says.**  Writes the u16 lookup entries (offset of each imported name) and fills the hash table.

**Needs.**
1. Entry offsets match the layout of the symbol table.
2. No more entries than the hash table was sized for.
3. Every offset fits u16.

**Checked by.**
1. lines 1293, 1319: offset advances by header + aligned name, like the writer.
2. line 1313.
3. line 1325: the test runs on the offset after this symbol, which is the next entry's offset, so it also fires when the last name only ends past 0xFFFF and every entry offset still fits (a spurious error by a few bytes); for a wrap it fires one symbol later than needed but before the next entry is written.

**Tried.**  Read. A program for the spurious error needs an import table of about 64 KiB; the judge cannot check a link diagnostic of that size within its limits, so it is not claimed as a bug.

**Open.**  unreachable: YAFF writer only: tcc_output_yaff (source/obj/tccyaff.c:1722) <- tccelf_output.c:231 under output_format YAFF; YAFF output is refused by the judge by design (it links ELF for QEMU) (caller tccyaff.c:1960). Not run: no program judged.

## `tcc_yaff_hash`

- hash: 32dfbafe39
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  ELF-style hash of a NUL-terminated name, used both to write and to look up the on-disk YAFF hash table.

**Needs.**
1. The same hash on every host that writes or reads a table (writer tcc_add_hash_entry and reader tcc_yaff_resolve).
2. name is NUL-terminated.

**Checked by.**
1. NOTHING: `*name++` is plain `char`, which is unsigned on ARM and signed on x86 hosts. Names with bytes >= 0x80 (UTF-8 identifiers) hash differently on a cross compiler and the device-native tcc, so a lookup in a lib written by the other would miss. ASCII names are unaffected. Arithmetic is on uint32_t, so no UB.
2. callers pass C strings.

**Tried.**  Not testable through the judge (needs a YAFF library produced on one host and read on another); read-only analysis. Verifier: out/v1.c did not run this function: the judge builds with `-fno-pic` (tests/ir_tests/qemu/mps2-an505/Makefile:133), which clears text_and_data_separation, so thumb_callee_assumed_local (arm-thumb-call.c:2262) never asks tcc_yaff_import_set_has; and it links static archives only, so tcc_yaff_resolve returns at line 367-368 before hashing. Unreachable through the judge; it runs in YasOS PIC builds with YAFF lib*.so files in the library paths.

**Open.**  Whether non-ASCII symbol names can reach a YAFF export table at all; a cast to `unsigned char` would settle it.

## `yaff_lib_read_exports`

- hash: e5965f7d9d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Reads a library's export region, lookup table and name hash from fd into `lib`, returning NULL or an error message and leaving partial buffers for yaff_lib_free.

**Needs.**
1. lib is zeroed first so yaff_lib_free is safe on every error path.
2. nsyms fits u16 lookup; region bounds are ordered and bounded.
3. Every lookup entry plus a YaffSymbolEntry lies inside the region; names are NUL-bounded.
4. nbucket != 0, nchain >= nsyms, sizes bounded so the multiplications cannot overflow.
5. Short or failed reads are detected.
6. Bucket and chain values are safe for the walker.

**Checked by.**
1. line 284 memset.
2. lines 287, 292, 295.
3. lines 311-313 and the NUL at line 300.
4. line 322 (max (0x200000+2)*4 bytes, no overflow).
5. lines 302, 309, 317, 328 (full_read returning -1 casts to a huge unsigned, so it also fails).
6. Partly: yaff_lib_find guards `i >= nsyms`, but NOTHING stops a chain cycle (chain[i]==i), so a corrupt library makes the lookup loop forever. lseek results are not checked either.

**Tried.**  No valid-program path: these are corrupt-file cases, which the judge cannot build as valid programs. Verifier: out/v1.c (struct copy, libc calls) ran the success path, 28 of 37 lines (the import set reads the YAFF lib*.so files of the library paths, from tcc_yaff_libtcc1_has); every error return (288-329) not run. Same output.

**Open.**  Chain cycle hang on a malformed library (yaff_lib_find, not this function). Unaligned YaffSymbolEntry access on strict-alignment hosts.

## `yaff_lib_free`

- hash: 796e1b0f89
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Frees the three buffers of a YaffLib.

**Needs.**  none beyond the types (pointers NULL or malloced; tcc_free of NULL is fine, and the memset in read_exports makes the failure path safe).

**Checked by.**  line 284 (memset) for the error path.

**Tried.**  Verifier: out/v1.c ran all 5 lines (after yaff_import_set_add); same.

**Open.**  Pointers are not cleared after the free; the success path never calls it from here.

## `tcc_yaff_resolve`

- hash: bec6f58b26
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Looks `name` up in each loaded YAFF library's hash and interns the first hit into dynsymtab_section, returning its index or 0.

**Needs.**
1. h equals the writer's hash of name (see tcc_yaff_hash).
2. Libraries in s1->yaff_libs are fully loaded (nbucket != 0).
3. The entry's name bytes follow the YaffSymbolEntry and are terminated.

**Checked by.**
1. NOTHING beyond the shared function (signedness caveat in tcc_yaff_hash).
2. tccyaff.c: caller registers only after yaff_lib_read_exports succeeds (line 265-268) and line 322 rejects nbucket 0.
3. line 300 NUL and line 312 bounds check.

**Tried.**  Read only. Verifier: out/v1.c ran only the early return at 367-368 (nb_yaff_libs is 0: the judge links static archives, no YAFF library is loaded at link); the lookup 369-379 is unreachable through the judge.

**Open.**  The size argument 1 and section index 1 are fixed constants; not verified against what consumers expect.

## `yaff_import_hash_at`

- hash: 1ef62a0e67
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Reads element k of a lib's boiled-down hash as u32 or u16 depending on `wide`.

**Needs.**  none beyond the types (k in range of the loaded array: callers guard `i >= nsyms` but the chain index nbucket + i relies on the array holding nbucket + nchain entries, which the builder of YaffImportLib must ensure).

**Checked by.**  NOTHING in this function; caller yaff_import_lib_has line 406.

**Tried.**  Verifier: out/v1.c did not run it: its only caller yaff_import_lib_has runs from tcc_yaff_import_set_has, which the judge's `-fno-pic` build never calls (see tcc_yaff_hash). Unreachable through the judge.

**Open.**  Whether the YaffImportLib builder checks the array length against nbucket + nsyms.

## `tcc_allocate_hash_table`

- hash: e2e8fb1f14
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Sets `nbucket`/`nchain` and replaces `bucket`/`chain` with fresh zeroed uint32 arrays of those lengths.

**Needs.**
1. `ht` points to a valid, writable YaffHashTable.
2. `number_of_buckets` is nonzero (tcc_add_hash_entry later does `h % nbucket`).
3. `nbucket*4` and `nchain*4` do not overflow uint32/size_t.

**Checked by.**
1. NOTHING in the function; callers tcc_output_yaff (code.md ~L1351-1357) pass `amount + 1` buckets, so nonzero.
2. tcc_mallocz aborts on OOM; no overflow check, counts are symbol counts from the same link (small).

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  Whether `unique_ptr_reset` frees an old array if the table is re-allocated: the callers only pass a `{0}` scoped table, so I did not look at a second call.

## `tcc_add_hash_entry`

- hash: 115b86cbbb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Inserts symbol index `i` for `name` into the SysV-style bucket/chain table: the bucket if empty, else the end of its chain.

**Needs.**
1. `ht->nbucket != 0`.
2. `i < ht->nchain` so `chain[i]`/`chain[idx]` stays inside the array.
3. `i != 0` for a real entry (0 means empty/end); i=0 is the dummy "" entry and is a no-op for lookups.
4. Each index is inserted once (a repeat would create a cycle in `chain`).

**Checked by.**
1. NOTHING here; callers pass `nbucket = amount+1` (tcc_output_yaff).
2. Callers tcc_yaff_write_exported_symbols_lookup bound `i` with `if (i >= h->exported_symbols_amount) break;` (code.md L784-785), and the imported variant does the same (not in this pack); nchain = amount.
3. The "" entry is added with i=0: bucket stays 0 -> harmless.
4. Callers increment `i` after each add (L787).

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  If two names hash to the same bucket and a chain loop is walked with a corrupt table it would not terminate; unreachable with unique indices. I did not fuzz it.

## `tcc_free_hash_table`

- hash: 4f691a6ba3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees both arrays through unique_ptr_reset(NULL) and zeroes the counts.

**Needs.**
1. `ht` is valid and its arrays were allocated by tcc_allocate_hash_table (or NULL).

**Checked by.**
1. Invoked as the cleanup of scoped_yaff_hash_table in tcc_output_yaff (both tables initialised `{0}`), so NULL arrays are the only other state.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  I did not check that unique_ptr_reset(NULL) tolerates already-NULL pointers beyond reading its use here.

## `tcc_write_hash_table`

- hash: d56795aa38
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Writes `nbucket`, `nchain`, then the bucket and chain arrays as little-endian uint32 words to `f`.

**Needs.**
1. `ht` was filled by tcc_allocate_hash_table.
2. Host endianness is little-endian (raw fwrite of uint32) or it is the target's.
3. The stream is positioned at the 4-byte aligned offset the header records (the caller pads).

**Checked by.**
1. NOTHING for 1/2: no check of fwrite results.
2. tcc_output_yaff pads to header.alignment before each call (L1361-1368, L1371-1378); but the padding loop writes `alignment - (off % alignment)` bytes, which is correct.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  Short fwrite (disk full) is ignored by this function and by its caller.

## `tcc_yaff_align`

- hash: c2b564d9eb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Rounds `size` up to a multiple of `header->alignment`.

**Needs.**
1. `header->alignment` is a power of two and nonzero (mask trick).
2. `size + alignment - 1` does not wrap uint32.

**Checked by.**
1. tcc_output_yaff sets `header.alignment = 4` (L1249) before any call.
2. NOTHING for overflow: sizes are names/section lengths, small.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  A non-power-of-two alignment from a foreign header (unit test passes 4 only) would give a wrong result; no caller supplies one.

## `tcc_yaff_sym_is_exported`

- hash: 97557d8d58
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 for a defined, GLOBAL or WEAK symbol of DEFAULT or PROTECTED visibility, else 0.

**Needs.**
1. `sym` points at a valid ELF symbol.
2. The same predicate is used by every counting pass and by the writers so the exported table and its lookup/hash agree.

**Checked by.**
1. L56-57 rejects SHN_UNDEF, L58-60 binding, L61-63 visibility.
2. The consistency is only by convention: tcc_yaff_write_exported_symbols (L708), tcc_yaff_write_exported_symbols_lookup (L774) and the symbol-relocation index maps (L556) all call this helper; the sizing pass is outside this pack.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  SHN_ABS/SHN_COMMON symbols with defined shndx pass the test and are written as CODE; not probed.

## `tcc_parse_object_name`

- hash: be49c20b1f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the pointer just past the YaffHeader, where the module name string lives.

**Needs.**
1. `header` points into a buffer holding the header followed by a NUL-terminated name.

**Checked by.**
1. NOTHING: no length check; only the unit test (test_tccyaff.c:91) calls it with a buffer sized for it.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. A unit test exists (test_tccyaff.c) but I did not run it.

**Open.**  Callers elsewhere: none found in libs/tinycc/source; the loader side is in the Zig kernel, not read.

## `tcc_get_offset_to_imported_libraries`

- hash: de9228a234
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Computes the file offset of the imported-library table as header + aligned name + aligned YaffArchSection.

**Needs.**
1. The image was written with the short (12-byte) arch section, i.e. `hot_text_end == 0`.
2. The name is NUL-terminated inside the buffer.
3. `header->alignment` valid.

**Checked by.**
1. NOTHING for 1: tcc_output_yaff writes `arch_section.size` bytes, which is sizeof(YaffHotTextArchSection)=20 when s1->hot_text_end is set (tccyaff.c:154, code.md L86), but this function always adds sizeof(YaffArchSection)=12 aligned.
2. NOTHING for 2.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. The only caller I found is test_tccyaff.c:107-111 (not run); the writer records `imported_libraries_offset` in the header instead.

**Open.**  Latent mismatch for --hot-text images; see /tmp/pack_reviews2/tccyaff.findings.md. Not a miscompile, no production caller found.

## `tcc_yaff_fill_arch_section`

- hash: 9a9e38b939
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Fills a YaffArchSection with the section size (short or hot-text), arch, EXACT_THUMB flag, float ABI, FPU kind and required-feature mask from TCCState.

**Needs.**
1. `header->arch` has been set before the call.
2. `out` is writable for the short section size; it is memset first.
3. For soft-float the FPU fields must be NONE (early return L111-116).
4. Every ARM_FPU_* value maps to the YAFF enum with the right feature bits.

**Checked by.**
1. tcc_output_yaff sets header.arch at L1179-1183 before calling at L1313.
2. memset L85.
3. L111-116.
4. switch L118-166 with a `default` of NONE.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. Used default FPU settings only; the hard-float, RP2350 and hot-text cases were not linked.

**Open.**  FPU enum cases other than the default build were not exercised; the `#if` branch for non-ARM targets is not compiled in this binary.

## `tcc_load_yaff`

- hash: 1d9cb44ccf
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Reads a YAFF header from `fd`, validates magic and version, registers its exports as a YaffLib and records the file as a dll reference.

**Needs.**
1. `full_read` returned a full header (its return is not checked).
2. Magic is "YAFF" and version equals YAFF_VERSION.
3. `yaff_lib_read_exports` returns with `lib` fully valid or frees it on error.
4. `s1->yaff_libs` grows by realloc and is only extended after success.

**Checked by.**
1. NOTHING for 1: the return value of full_read at L175 is ignored, so a short file leaves the header partly uninitialised and the magic check reads stack garbage.
2. L176-177.
3. L179-181 (version), L186-191.
4. L192-195 registers after success.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. Did not load a YAFF file as a link input (only wrote them).

**Open.**  Whether full_read zero-fills / the 1 case of truncated input should be an error: not verified, left as an observation.

## `yaff_lib_find`

- hash: 63ae84e060
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Looks up `name` with hash `h` in the library's SysV-style bucket/chain table and returns its YaffSymbolEntry or NULL.

**Needs.**
1. `lib->hash` has the layout [nbucket, nchain, buckets..., chain...] with `nbucket != 0`.
2. `h` is tcc_yaff_hash(name), the same hash the writer used.
3. `lib->lookup[i]` is an offset inside `lib->region` and the name is NUL-terminated.

**Checked by.**
1. NOTHING for 1: `h % nbucket` has no zero guard (nbucket of a corrupt file could be 0); the writer always writes `amount+1`.
2. Caller guarantee only.
3. L214-215 bounds `i` against `lib->nsyms` (chain guard); the offset in `lookup[i]` and the string end are not bounds-checked.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  Also chain-cycle handling: a cyclic chain with valid indices would loop forever; I did not test a corrupt file.

## `tcc_yaff_write_local_relocations`

- hash: 96b38fdbe9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Writes one (section:2,index:30 | target_offset) pair per R_RELATIVE entry of .rel.got that points to code (functions only) or data, then the rodata anchor, and returns the count.

**Needs.**
1. `.got` data holds the resolved address at the slot and the symbol type in the following word (fill_local_got_entries).
2. The text/rodata/data/bss ranges have final sh_addr.
3. `reloc_index` fits in 30 bits.
4. Non-function code addresses are skipped (loader resolves them); entries outside all sections get DATA with the raw value.
5. The returned count equals the number of records written.

**Checked by.**
1. NOTHING for 1 beyond `!s1->got || !s1->got->reloc` (L229-233): no check that got_offset + 8 <= got size.
2. Ranges L261-280.
3. NOTHING: no check on got_offset/8 < 2^30.
4. L293-297 skip; L281-286 fallback logs a WARNING only.
5. ++count at L316 plus anchor L319.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  The word is packed by hand (L302-314) to avoid a known native-tcc bitfield miscompile; I did not look for a docs/bugs report matching that comment.

## `tcc_yaff_write_data_relocations`

- hash: 0a0277f9bb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  For every ABS32/RELATIVE reloc outside .rel.got writes a YaffDataRelocationEntry (to, section, from), GOT-indirect for undefined symbols, and returns how many.

**Needs.**
1. Relocation sections' r_offset is absolute for SHF_ALLOC ones, section-relative otherwise (L406-413).
2. The patched word's current value is readable from rodata, data or GOT data (L420-450).
3. A value below rodata is code (gets Thumb bit unless STT_OBJECT) else data region offset.
4. Imported symbols resolve to a GOT slot via got_offset or the PLT literal.
5. Every other reloc type is link-time resolved; unknown types only warn.
6. Relocation inside bss is an error.

**Checked by.**
1. L406-413.
2. L414-418 (below rodata), L420-450 (the three source areas; the GOT branch checks data_offset L438).
3. L452-468.
4. L382-393: NOTHING checks `attr` non-NULL or that got_offset is nonzero, so an imported symbol with neither slot yields got_index 0 silently.
5. L480-517 list the safe types; L518-522 default warns.
6. L430-434.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. The probe has fn-pointer and pointer-table relocations (ABS32 into .data) and an undefined `ext_fn` address, so both the imported and local paths are in the input; I did not decode the emitted records.

**Open.**  Entries with `sym_idx != 0 && s->link` assume the link is a symbol table with that index; the `attr->got_offset == 0 && plt_offset == 0` silent case is not tested.

## `tcc_yaff_write_symbol_table_relocations`

- hash: d4d9c5370d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Writes a YaffSymbolTableRelocationEntry for each GLOB_DAT/JUMP_SLOT/GOT32 in dynsym-linked relocation sections, marking exported/function-pointer/PLT-call and giving the 1-based import or export index.

**Needs.**
1. `s1->dynsym` exists and every relocation's symbol index is < the dynsym count.
2. Import/export index maps match the order tcc_yaff_write_imported/exported_symbols write.
3. GLOB_DAT of an undefined symbol is a function pointer iff a JUMP_SLOT for it exists; exported ones by STT_FUNC.
4. `.got` slot size is 8 bytes (index = offset/8).
5. Other relocation types are ignorable; unknown warn.

**Checked by.**
1. NOTHING: `symbol_index` is used at L618 and in `imported_idx[symbol_index]`(L642) without a `< dynsym_count` check (only has_jump_slot is bounds checked, L591, L632); dynsym is internally generated, so assumed.
2. L549-560 builds maps with the same condition used by tcc_yaff_sym_is_exported (L556).
3. L576-595, L630-635.
4. NOTHING checks the 8-byte assumption; the section index `(r_offset - got->sh_addr)/8`.
5. L648-675 list, L670-674 default warns.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  The `has_jump_slot &&` factor at L632 is always true (pointer just allocated); harmless. A symbol that is neither undefined nor exported (e.g. local in dynsym) gets exported_idx 0.

## `tcc_yaff_write_exported_symbols`

- hash: aa234e2b58
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Writes the exported-symbol table: a null entry plus one YaffSymbolEntry and padded name per exported dynsym, returning the count (including the null entry).

**Needs.**
1. The returned count equals what the header sizing pass computed (the lookup relies on it).
2. Offsets: code symbols get the Thumb bit unless STT_OBJECT, data symbols are mapped with tcc_yaff_data_region_offset.
3. Names are padded to header alignment.
4. `st_shndx` not text/data/rodata/bss is treated as code.

**Checked by.**
1. NOTHING here; tcc_yaff_write_exported_symbols_lookup caps at `h->exported_symbols_amount` (L784) so a disagreement cannot overflow the hash table, but nothing makes the file consistent.
2. L725-738.
3. L749-753.
4. L721-724: an absolute or common symbol is written as code with Thumb bit; NOTHING rejects it.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  SHN_ABS exported symbols (e.g. linker-defined constants) are written as code with offset|1; not tested.

## `tcc_yaff_write_exported_symbols_lookup`

- hash: 12bed5f8f4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Writes the lookup table (symbol_offset per entry, 16-bit offsets) and fills the exported hash table in the same order as the symbol table.

**Needs.**
1. The filter and order equal tcc_yaff_write_exported_symbols (same helper tcc_yaff_sym_is_exported).
2. `current_offset` advances by 4 + aligned name length for each entry, matching the 4-byte entry header size.
3. `i` stays below `h->exported_symbols_amount`.
4. The accumulated offset fits 16 bits (error otherwise).

**Checked by.**
1. L774 shares the predicate.
2. L769, L790: 'sizeof(uint32_t)+4' for the null entry and sizeof(uint32_t) afterwards: NOTHING ties these to sizeof(YaffSymbolEntry); correct only if that struct is 4 bytes (the null entry is 4 + 4 pad bytes).
3. L784-785 break.
4. L792-794 tcc_error_noabort (the file is still written).

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  `entry.symbol_offset` is assigned before the L784 break; harmless. The lookup is written even after the 64 KiB error.

## `tcc_yaff_prepare_init_fini`

- hash: a17777e4ef
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Moves .init_array/.fini_array contents (with their relocations) into .data behind a {init_count, fini_count} header, defines local `__yaff_initfini`, and neuters the old sections.

**Needs.**
1. `.init_array`/`.fini_array` data are PTR_SIZE-multiples.
2. `data_section` can grow (section_ptr_add) before layout; the code runs before relocation processing.
3. The copied relocations use the same symbol indices (same symtab).
4. `__yaff_initfini` may exist as an undefined extern from crt1.o and must be turned into a local defined symbol.
5. After this the originals do not generate duplicate relocations.

**Checked by.**
1. NOTHING for alignment of data_section.data_offset before writing the header.
2. L837-841, L854-858 copy reloc type and sym with new offset; addend is read from the copied data.
3. L871-892: linear scan, converts all matches, else puts a new symbol.
4. L897-916 set sh_type to NULL for the section and its reloc.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. The probe has an `__attribute__((constructor))` so the init_array path ran once at link; no fini_array and no crt1.o extern symbol were in the input.

**Open.**  The case where the symbol exists but a hash chain (find_elf_sym) still points at the old undefined entry was not looked at.

## `tcc_yaff_write_section_image`

- hash: d639d26b81
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Writes a section's bytes (spilled or in memory) padded with zeros up to `sh_size`.

**Needs.**
1. `s->data` valid for min(data_offset, sh_size) bytes unless spilled.
2. A spilled section is written by section_spill_write with sh_size bytes.

**Checked by.**
1. L922 takes min; L925-929 spill path; L932-933 zero fill.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  Callers materialise text/rodata/data/got/plt before (tcc_output_yaff L1127-1133); debug sections via section_materialize. I did not look at a spilled section.

## `tcc_yaff_pad4`

- hash: 22163a2d7b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Writes zero bytes until the file position is a multiple of 4.

**Needs.**
1. `f` is seekable (ftell succeeds, not -1).

**Checked by.**
1. NOTHING: ftell returning -1 would make `at & 3` true forever (infinite loop of fputc); callers write regular files.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured.

**Open.**  Not exercised with a non-seekable stream.

## `tcc_yaff_is_debug_section`

- hash: 4dad63832a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns nonzero for a non-empty `.debug_*` section that is not a relocation section.

**Needs.**
1. `s` is a valid Section or NULL; `s->name` is NUL-terminated.

**Checked by.**
1. L950 handles NULL, SHT_RELX and the empty case.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. (-g link ran this).

**Open.**  none

## `tcc_yaff_write_debug`

- hash: 1db4a3164c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends the debug blob (header, section table, names, region descriptors, DWARF sections, symtab/strtab) after the loader-visible image and returns its length.

**Needs.**
1. `regions[6]` holds at most text, plt, rodata, data, bss, got; `names` and the table are sized by the first counting pass and refilled identically by the second.
2. `index[]` maps ELF section numbers to table entries; sections whose sh_num no longer matches are dropped.
3. symtab and strtab both exist or neither; the symtab is written locals first and `info` = the local count.
4. The blob is 4-aligned between entries and `dh.size` equals the real bytes written.
5. `s` found for every non-NOBITS entry.

**Checked by.**
1. L965-971: at most 6 regions; the array is sized 6.
2. L973-993 vs L1001-1046 repeat the same loop; the second `names_size` restarts at 1 and ends equal.
3. L1022-1025 (sh_num check).
4. L1040-1056 and L1090-1099.
5. L1019-1020 for the offsets, L1062 dh.size; L1069-1081 — NOTHING checks `s != NULL` for a SYMTAB/other entry: if the symtab's sh_num does not map back (L1023-1025 not satisfied), `for_each_elem(s,...)`/write_section_image dereference NULL.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. -g link produced a 2340-byte image without a crash; I did not parse the blob.

**Open.**  Whether `symtab->sh_num` is always valid at this point (reorder_sections) was not verified; if not, the NULL deref above would be a crash.

## `tcc_output_yaff`

- hash: cf56847ddd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Writes a whole YAFF image: header, name, arch section, libraries, relocation tables, symbol tables, hash tables, section images and optional debug blob, then rewrites the header and returns 0 or -1.

**Needs.**
1. No prior errors; layout done so sh_addr/sh_size are final.
2. Only text/rodata/data/bss/got/plt allocated sections may exist (L1162-1173).
3. The counts written into `header` equal what the file contains (symbol counts feed hash table sizes).
4. `s1->got` is non-NULL (L1242, L1280, L1382, L1413 dereference it unguarded while L1130 tests it).
5. The offsets recorded are 16-aligned for text, 4-aligned for tables.
6. Arch section length is the aligned section size used consistently.
7. Each noabort diagnostic makes the return -1.

**Checked by.**
1. L1153-1156, L1174-1175.
2. L1162-1173.
3. Counts passed through header fields L1340-1358.
4. NOTHING: L1130 suggests got may be NULL, L1242 does not check.
5. L1361-1378 (pad), L1384-1389 (text).
6. L1314-1322 uses arch_section.size; the reader helper uses a fixed sizeof (see tcc_get_offset_to_imported_libraries).
7. L1425-1427.

**Tried.**  Wrote /tmp/pack_reviews2/tccyaff/probe.c (extern fn/data, exported + weak globals, pointer tables, function-pointer GOT slots, a constructor); armv8m-tcc -ccompat -c, then `-shared -nostdlib` and `-shared -g -nostdlib` linked it to a file starting `YAFF` (764 / 2340 bytes) with no diagnostics. I did not parse the output with the loader or diff it against gcc (no gcc equivalent of this writer), and I did not run review_pipeline.py eval, so line coverage is unmeasured. Both normal and -g outputs were produced; share-rodata, hot-text, imported libraries and multiple dll refs were not in the input.

**Open.**  The rodata/data/bss padding computations at L1190-1245 were not checked against the loader. If got is truly never NULL the L1130 guard is dead.
