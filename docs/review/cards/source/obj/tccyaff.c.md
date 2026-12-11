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
