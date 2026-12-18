# source/obj/tccelf_layout.c

## `layout_sections`

- hash: aff557817f
- status: draft
- report: init-array-section-size-padded-to-alignment.md, orphan-data-section-after-ramfunc-has-no-load-address.md, phdr-count-short-on-alternating-memory-regions.md, const-array-named-section-made-writable.md
  tccelf_layout__sort_sections/orphan-code-section-placed-in-ram-out-of-branch-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: fact

**Says.**  Assigns each allocated section an address and file offset in sorted order, opens a PT_LOAD at each flag/region change, and fills the non-LOAD program headers.

**Needs.**
1. phdr array is large enough for every PT_LOAD opened.
2. Each section's sh_addr is aligned and sh_offset advances by padding and size consistently.
3. sh_size after rounding still describes the section's contents (array sections such as .init_array).
4. Every PT_LOAD has p_vaddr/p_filesz/p_memsz matching its sections (NOBITS tail not in filesz).
5. Writable segments with file contents carry the LMA the boot copy expects.
6. Region/explicit-address switches save and restore the right counter (cur_mr).
7. The non-LOAD headers land after the PT_LOADs even when no PT_LOAD opened.

**Checked by.**
1. NOTHING (open report phdr-count-short-on-alternating-memory-regions.md covers it)
2. 898-902
3. NOTHING (line 903 rounds all sections)
4. 942, 963, 971-972
5. NOTHING in this function (tccelf_output.c:1531-1560 range fixup only; an orphan segment split off by a flag change is missed)
6. 850-852, 862-865
7. 979

**Tried.**
- out/od.c, em.c, nb.c, ia_ctl.c: orphan data, zero-size sections, NOBITS asm section, init_array without padding: same.
- 5: out/rfm.c, rf.c: writable orphan after `.data.ramfunc`: o0 (orphan-data-section-after-ramfunc-has-no-load-address.md). rf.c's `myconst` const array reads 0 too: open const-array-named-section-made-writable.md.
- 3: out/ia.c: aligned(8) init_array entry: o0, HardFault at PC 0 (init-array-section-size-padded-to-alignment.md).
- 6: out/org.c with org.ld, out/nm.c with nomem.ld (aligned section at MEMORY origin, explicit-address sections): linked by hand only; the judge rejects them (the ASan host has no such script), no verdict.

**Open.**  The judge ran 120 of 161 lines; not run: 691-740 (phdr counting branches), 788, 814, 847-854 (explicit-address sections), 881-889 (linux_layout, x86_64 only), 894, 919-920 (TLS), 940, 949-956 (RELRO), 981, 988, 1005-1018 (interp/PT_PHDR); YAFF and DLL paths never ran. Condition 1, 6 and the multi-region paths were not probed with the judge (it has no linker-script option). Carried over: an orphan or explicit-address first section for the `cur_mr == 0` first-PT_LOAD rule (line 926) was not tried; the old pack's `out/heapcode.c` (orphan code called through a pointer) was unclean under ASan and not rerun.

## `sort_sections`

- hash: 4a8d7601ac
- status: draft
- report: orphan-code-section-placed-in-ram-out-of-branch-range.md, orphan-data-section-after-ramfunc-has-no-load-address.md, phdr-count-short-on-alternating-memory-regions.md, linker-script-output-sections-past-32-interleaved.md, const-array-named-section-made-writable.md
- by: Sonnet 5.5 (Claude Code), verified by claude-sonnet-5-5, 2026-12-16
- kind: fact

**Says.**  Writes into `sec_order` the layout order of all sections and, in its second half, each one's segment flags (bit 8 = starts a header); returns the counted number of headers; sets `d->shnum`; adds `SHF_WRITE` to sections of class 0x140-0x14f.

**Needs.**
1. Every section 1..n-1 appears in `sec_order` exactly once, and both halves of the array are large enough.
2. A section that goes to the file has a class below 0x900, one without a name does not, and `shnum` counts exactly the former.
3. In one segment with the same flags, no section with file contents follows a NOBITS one.
4. Each linker script output section has its own class, so its inputs stay contiguous and in script order.
5. Within an output section the order is pattern, then name for SORT(), then input order.
6. A writable orphan with file contents gets a place that is loaded or copied by startup.
7. Flags added here (`SHF_WRITE`) do not change how a later rule of this function places the section.
8. A section not in the script is placed with sections of matching permissions (code in executable memory, read-only data in ROM).
9. The returned count is at least the number of PT_LOADs `layout_sections` opens.
10. RELRO sections are marked (bit 4) so PT_GNU_RELRO covers them.

**Checked by.**
1. 608-622 (counting sort, `count` of size max_k+2, classes >= 0); caller `tccelf_output.c:1509` allocates 2*nb_sections.
2. 429-446, 637-638.
3. Classes 0x70 / NOBITS at 520, x86 `.got` 499, writable orphans 586-591. NOTHING for NOBITS and PROGBITS inputs matched into one script group (583-584 drops the sub-class), nor for ARM `.got` (class 0x170, same as `.bss`) without a script.
4. 582-584 only for indices 0..31. NOTHING above: `LD_MAX_OUTPUT_SECTIONS` is 64, and 583 merges outputs 31..63.
5. 364-391 (only for classes below 0x120, which 4 covers).
6. 416-423, 586-590; TLS and `.data.ramfunc` cases: see the report.
7. NOTHING: 542 adds `SHF_WRITE` before 586 reads it, so a const object with relocations in an unlisted section is placed as writable data.
8. NOTHING beyond the data rule at 586 (see the orphan-code report).
9. 639-658 count flag changes; the margin is in `layout_sections` (see the phdr report).
10. NOTHING: 648 tests class 0x240, which no section can have (`j` is 0x100 for every ALLOC section), so 649 is dead.

**Tried.** (all through `out/`; "same" = attacked, not guarded)
- 3: `e.c` asm `%nobits` `.data.aaa` before initialised `.data.zzz`: same, but tcc's assembler made it PROGBITS, so the condition was not attacked. `f.c` -fPIC weak and `.bss`: same. `c.c` named writable/bss/empty sections: same.
- 4: judge cannot pass a script. Link only, not run: `out/many.ld` + `out/many.c` with `-Wl,-oformat=elf32-littlearm`: outputs `.a {.a0 .a1}` and `.b {.b0 .b1}` (indices 31, 32) come out as `.a0 .b0 .a1 .b1`. Condition false; confirmed against arm-none-eabi-ld at verification (linker-script-output-sections-past-32-interleaved.md).
- 7: `a.c` const struct with pointer in `mycfg`, `b.c` two of them via `__start_/__stop_`, `g.c` with -ffunction/data-sections, `i.c` names `.ARM.*`, `.rodata.*`, `.data.rel.ro.*`, `.text.*` with -g -fsanitize=undefined: all same (the mps2 script copies the orphan with `.data`).
- 8: `i.c`, `c.c` read-only orphans: same.
- 10: no runtime effect on bare metal; not tested.
- `d.c` constructors, destructor, const pointer arrays: same. `h.c` `_Thread_local`: known refusal (thread-local-not-implemented.md).

**Open.**
- 643-646 (NetBSD) is not compiled for this target; TLS flags were not attacked (tcc refuses `_Thread_local`).
- Carried over: a script that alternates memory regions (item 9) cannot be run by the judge; the section flags are taken as given (a const array flagged writable, const-array-named-section-made-writable.md, is placed as data).
- Lines that never ran: 442 (non-ELF output), 460, 466, 473, 479, 504-506, 510, 516, 524, 583, 649. Non-ELF (YAFF) output and the x86_64 no-script layout were not judged.
- The clamp at 583 (and `os <= 31` at 421) needs a script with more than 32 output sections. With the default YAFF output such a script is refused for other reasons, so only ELF output is affected.
- Every `.rodata` is class 0x140 and so gets `SHF_WRITE` at 542: its segment is RW. No program output depends on it on bare metal; on a hosted ELF target it would lose write protection.
- ARM ELF without a linker script (`.got` after `.bss`, the case the comment at 408-411 describes) was not run.

## `fill_got_entry`

- hash: 3a6b8f91a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Writes the symbol's value into its GOT slot (x86_64 static-exe path only).

**Needs.**
1. rel's symbol index is valid in symtab_section
2. a zero got_offset means no slot
3. the GOT slot lies inside s1->got

**Checked by.**
1. caller fill_got (relocs of sections linked to symtab)
2. line 34-35
3. line 36 section_reserve

**Tried.**  Before the rework (2026-12-09): not reached by any judged program: fill_got runs only for TCC_OUTPUT_EXE with static_link (tccelf_output.c:1600-1601); the judge links dynamically-laid-out images (p1.elf has a PT_DYNAMIC header) and `-static` is not a flag the judge accepts. Correction (verifier): ARM is not excluded by the code: with -static fill_got runs on ARM too, and its x86_64 case labels are numbers that are ARM reloc types as well (3 R_ARM_REL32, 9 R_ARM_SBREL32, 41 R_ARM_TARGET2, 42 R_ARM_PREL31), so an ARM static link would call fill_got_entry for those relocs (writes st_value into the symbol's GOT slot when it has one). Not run. Rework 2026-12-10: the judge compiles and links an out/ program in one tcc run (the an505 Makefile puts a source outside its directory straight into the link line, Makefile:247-249,266), so `#pragma comment(option, "-static")` under `#ifdef __TINYC__` (tccpp.c:5046 -> tcc_set_options -> libtcc.c:4811) makes the link static (no PT_DYNAMIC in the ELF). out/s1.c (function pointers through a static table, a global through a volatile pointer), out/s2.c (same, `// flags: -fpic`, overridden by the Makefile's later -fno-pic), out/s3.c (plus a top-level asm `.long g - .`), out/s4.c (plus `#pragma comment(option, "-fpic")`, which did not make PIC code: the literals stay R_ARM_ABS32): all `same`, fill_got_entry 7 of 9 lines ran (not 36, 40: every reloc of types 3/4/9/41/42 it saw had got_offset 0, the return at 35).

**Open.**  lines 36/40 (a nonzero got_offset: a symbol with a GOT slot that also has a reloc of number 3, 4, 9, 41 or 42) not reached: the judged code is non-PIC (-fno-pic -mno-sb-relative-got in TCC_FLAGS, Makefile:133), so no ARM GOT slot is made for a program symbol; x86_64 static link not run (x86_64 packs link on the host without -static).

## `fill_got`

- hash: 46d0baf535
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Scans symtab-linked reloc sections and fills the GOT slot for GOT/PLT-type x86_64 relocations.

**Needs.**
1. only x86_64 GOT/PLT relocation types need a slot
2. relocs of sections not linked to symtab are skipped

**Checked by.**
1. switch at 61-70
2. line 57-58

**Tried.**  Before the rework: a judge program with function pointers: fill_got did not run (the judge's link is not -static; see fill_got_entry for the ARM -static case and the shared x86_64/ARM reloc numbers). Rework 2026-12-10: run statically via `#pragma comment(option, "-static")` (see fill_got_entry): out/s1.c..s4.c, 12 of 13 lines ran (not 58), same.

**Open.**  nothing beyond fill_got_entry's open line: on ARM the switch matches reloc numbers 3, 4, 9, 41, 42 (R_ARM_REL32, R_ARM_LDR_PC_G0, R_ARM_SBREL32, R_ARM_TARGET2, R_ARM_PREL31), not ARM GOT relocs; with no GOT slot that writes nothing.

## `fill_local_got_entries`

- hash: 6a958b4469
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  For each R_RELATIVE in .rel.got stores the symbol type in the slot's second word and rewrites the reloc to symbol-less form with the final address as addend.

**Needs.**
1. each R_RELATIVE reloc's symbol has a got_offset matching the reloc's slot
2. the GOT slot has PTR_SIZE bytes after offset for the type word (8-byte entry)
3. sym->st_value is final (layout done) when called
4. s1->got non-NULL

**Checked by.**
1. line 90-91 (reports with noabort, continues)
2. NOTHING in this function (put_got_entry reserves the entry size)
3. tccelf_output.c: caller runs after relocation
4. line 80 and caller `else if (s1->got)`

**Tried.**  Judge program p1.c (static function pointers table): only 4 of 14 lines ran (got->reloc empty; ARM code uses no GOT slot here), so condition 2 not exercised.

**Open.**  Whether put_got_entry reserves 8 bytes per entry on ARM was not read.

## `bind_libs_dynsyms`

- hash: ac8ebe27aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Exports defined global symbols that a loaded library names (or all under -rdynamic) into dynsym, and warns about undefined non-weak ones.

**Needs.**
1. name lookup via tcc_dynsym_find is correct
2. local/hidden/internal symbols are not exported
3. weak undefined stay silent

**Checked by.**
1. tccelf_sym.c: tcc_dynsym_find
2. line 216 (elf_sym_is_module_local)
3. line 226

**Tried.**  p1.c ran 8 of 14 lines (no libs loaded); no library path exercised.

**Open.**  Library-loading paths (lines 218-227) not run.

## `export_global_syms`

- hash: f413e1564b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds every non-local, non-hidden symbol to dynsym and records its dyn_index.

**Needs.**
1. only non-local, non-hidden/internal symbols exported
2. sym_attr allocated for index (alloc=1)

**Checked by.**
1. line 245
2. line 250

**Tried.**  Not run in the judge: its only caller (tccelf_output.c:1443) is the non-EXE (shared library) branch, and the judge builds executables only (no -shared). Rework 2026-12-10: `#pragma comment(option, "-shared")` in a one-run compile+link does produce shared output, but the image does not run in the QEMU harness (HardFault, PC=0x00000000; tcc_run job sh.c), so no judged program can run it and give a verdict.

**Open.**  unreachable: its only caller is tccelf_output.c:1443, the non-EXE branch inside `if (!s1->static_link)` (1389): -shared output only; the judge runs an executable ELF on QEMU (Makefile:266, qemu_run build_qemu_command), -shared is not a `// flags:` flag (review_pipeline.py:175), and a -shared image made through `#pragma comment(option)` faults at PC 0, which is the request, not a defect.

## `ld_find_output_section_idx`

- hash: ad774b8aa8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to ld_find_output_section on the linker script.

**Needs.**
none beyond the types

**Checked by.**
trivial (note: s1->ld_script non-NULL is assumed; ld_order_within_output_sections dereferences it at 371 only after os>=0)

**Tried.**  -

**Open.**  Callers guard `ld` before (tccelf_ld.c 732).

## `ld_section_matches_output`

- hash: 3b6cea7758
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when the section name maps to output section os_idx.

**Needs.**
none beyond the types

**Checked by.**
trivial

**Tried.**  Not run, and no program can run it: it has no caller in the tree (declared in tccelf_priv.h:205, never called; verifier grep).

**Open.**  unreachable: dead code, no caller in source/ (grep ld_section_matches_output: only its definition tccelf_layout.c:338 and declaration tccelf_priv.h:205).

## `ld_order_within_output_sections`

- hash: 79318b8420
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stable-sorts each run of equal ld-class sections (0x100..0x11f) by pattern index, then by name for SORT patterns, then by input index.

**Needs.**
1. sec_cls is grouped (equal classes contiguous) in sec_order
2. pat/by_name indexed by section number < nb_sections
3. orphan (os<0) goes last
4. p within nb_patterns before reading patterns[p]
5. insertion sort is stable and tie-break v<u compares section indices

**Checked by.**
1. caller (sort order built before this call)
2. sec_order values are section indices, sized with nb_sections
3. line 370
4. line 371
5. line 380-385

**Tried.**  p1.c: 31 of 32 lines ran (line 383, SORT, not run); by_name for sections with no SORT pattern cannot hit 382. No linker-script program written.

**Open.**  Condition 1 and the SORT name compare path (383) not exercised with a linker script.

## `ElfW`

- hash: 4f92f9fcad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  fill_phdr: fills a program header from a section and defaults flags to PF_R, paddr=vaddr, memsz=filesz.

**Needs.**
none beyond the types (s may be NULL: other fields left to the caller)

**Checked by.**
trivial

**Tried.**  This section is fill_phdr (tccelf_layout.c:661; the judge names it `ElfW` and so cannot count its lines). It ran in p1.c: the image has a PT_DYNAMIC program header (readelf -l, verifier), which only fill_phdr writes (line 984).

**Open.**  nothing

## `put_dt`

- hash: d46d0e1467
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a dynamic tag/value entry to the dynamic section.

**Needs.**
none beyond the types

**Checked by.**
trivial

**Tried.**  -

**Open.**  nothing

## `update_reloc_sections`

- hash: 74cc14c3de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Packs non-PLT reloc sections contiguously after the first, recording total address and size for the dynamic section.

**Needs.**
1. reloc sections are laid out in section order and the first nonempty one defines rel_addr
2. PLT reloc section excluded
3. sections of size 0 at the start do not break the base

**Checked by.**
1. line 1132-1136
2. line 1130
3. rel_size==0 test re-picks the next section as base (line 1132)

**Tried.**  p1.c ran 12 of 14 lines; the shift path 1139-1140 was not reached (single reloc section).

**Open.**  Multiple reloc sections not tried.

## `bind_exe_dynsyms`

- hash: 87b622c00b
- status: draft
- report: weak-undefined-called-function-gets-plt-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  For an executable link, walks symtab and, for every undefined symbol that a loaded shared/YAFF library exports, adds a PLT-style dynsym (FUNC/IFUNC) or a .bss copy plus R_COPY (OBJECT); an undefined symbol no library provides is an error unless weak or `_fp_hw`.

**Needs.**
1. An undefined symbol's st_name lies inside the strtab (line 125 check).
2. A symbol found in a library is bound only for non-PIE; PIE leaves it to the dynamic linker.
3. For FUNC/IFUNC the dyn_index is stored on the executable's symbol index (not a shadowed or wrong one).
4. For OBJECT the copy in .bss is aligned for the object's real alignment and bss_section's sh_addralign covers it.
5. The weak-alias scan copies only a true alias (same value, same object), not an unrelated global that shares st_value (e.g. 0, or an undefined entry).
6. bss data_offset grows by the copied size so later copies do not overlap.
7. Only a symbol no library defines and that is weak (or _fp_hw) is silently accepted; a weak undefined symbol that no library defines gets no PLT entry.
8. A library symbol of another type (NOTYPE, TLS, SECTION) is not silently dropped while the symbol stays undefined.

**Checked by.**
1. tccelf_layout.c: 125.
2. tccelf_layout.c: 137-138.
3. tccelf_layout.c: 151-152.
4. NOTHING (fixed 16 at line 160; no sh_addralign update, no use of the library symbol's alignment).
5. NOTHING (line 169 compares st_value and bind only; no size, type or shndx test).
6. tccelf_layout.c: 179-180.
7. tccelf_layout.c: 187 (strong undefined -> error 192). The weak part is the open report.
8. NOTHING (lines 141/154 have no else; the symbol stays undefined with no diagnostic).

**Tried.**
4, 5, 8: not reachable in the judge: it links static bare-metal images, so tcc_dynsym_find never returns an index; no program can supply a shared library.
7: out/w1.c (weak undefined variable and called weak function): missed, only 9 of 38 lines ran (the weak path, line 187); output not compared to a hit.
7: out/w2.c (strong undefined function behind a branch): rejected by the host linker, so it gives no verdict; the tcc error at 192 was not seen.

**Open.**  Weak: the code hardly ran. Lines 126-131, 137-180 and 192 never ran under the judge (no shared library on this target), so conditions 2-6 and 8 are read, not run. No new bug found; reading only suggests 4, 5 and 8 as candidates if a dynamic-link test setup (YAFF library) is ever available.

## `set_sec_sizes`

- hash: 9ef9d8794b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Sets final `sh_size` (and `SHF_ALLOC` on dynamic relocation sections under `TCC_OUTPUT_DYN`), suppresses `.ARM.exidx` and `.stab*` sections, and returns the count of relocations targeting executable sections (`textrel`).

**Needs.**
1. Non-`SHF_ALLOC` `SHT_RELX` sections whose target `s1->sections[s->sh_info]` is `SHF_ALLOC` are promoted to `SHF_ALLOC` with `sh_size = count * sizeof(ElfW_Rel)` under `TCC_OUTPUT_DYN` (and `textrel` counts `SHF_EXECINSTR` targets), or keep `sh_size = data_offset` under `TCC_OUTPUT_FORMAT_YAFF`.
2. Remaining `SHF_ALLOC` sections, `SHT_ARM_ATTRIBUTES` (on ARM), and all non-reloc sections when `s1->do_debug` get `sh_size = data_offset`.
3. `SHT_ARM_EXIDX` (on ARM) and `.stab`/`.stabstr`/`.rel.stab*`/`.rela.stab*` have `sh_flags = 0` and `sh_size = 0`.
4. Any `SHT_ARM_EXIDX` section is cleared before a relocation section referencing it (`s->sh_info`) is checked for `SHF_ALLOC`.

**Checked by.**
1. `source/obj/tccelf_layout.c:267-293` (and `prepare_dynamic_rel` in `source/obj/tccelf_reloc.c:277`).
2. `source/obj/tccelf_layout.c:295-302`.
3. `source/obj/tccelf_layout.c:306-320`.
4. NOTHING (relies on `.ARM.exidx` preceding `.rel.ARM.exidx` in `s1->sections`).

**Tried.** `out/hello.c`, `out/test_debug.c` (`-g`), `out/test_stab2.c` (`.stab`/`.stabstr`), `out/test_attrs_ctors.c` (`.ARM.attributes`) — all `same` (up to 21 of 29 lines). `TCC_OUTPUT_DYN` (272-280) and `TCC_TARGET_YAFF` (291) do not run in the bare-metal ELF judge.

**Open.** `TCC_OUTPUT_DYN` and `TCC_TARGET_YAFF` paths were not executed under the bare-metal ELF judge.

## `fill_dynamic`

- hash: d4aaabc163
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Appends ELF `.dynamic` entries (`DT_HASH`, `DT_GNU_HASH`, `DT_STRTAB`, `DT_SYMTAB`, relocations, PLT/GOT, symbol versioning, init/fini arrays, `DT_DEBUG`, `DT_NULL`) using `dyninf` and current section addresses/sizes.

**Needs.**
1. `dyninf->dynamic`, `dyninf->dynstr`, `s1->dynsym->hash`, and `dyninf->gnu_hash` are allocated before the call.
2. Whenever `s1->plt && s1->plt->reloc`, `s1->got` is non-NULL (`DT_PLTGOT`).
3. Both calls to `fill_dynamic` (sizing before `layout_sections` and filling after) see the same presence of optional entries (`.preinit_array`, `.init_array`, `.fini_array`, `.init`, `.fini`, `plt->reloc`, `versym`/`verneed`).
4. When `versym_section && verneed_section` are non-NULL, `dt_verneednum` matches the `verneed` entry count.

**Checked by.**
1. `source/obj/tccelf_output.c:1414-1420, 1449, 1497-1498`.
2. `source/obj/tccelf_reloc.c:403-404` (`put_got_entry` always allocates in `s1->got`).
3. `source/obj/tccelf_output.c:1500-1501, 1596-1597`.
4. NOTHING (guaranteed by `version_add` / dynamic symbol loading).

**Tried.** `out/hello.c`, `out/test_attrs_ctors.c` (`.init_array`/`.fini_array`/`.init`/`.fini`), `out/test_preinit.c` (`.preinit_array`), `out/test_debug.c` (`DT_DEBUG`) — all `same` (36 of 43 lines covered across runs).

**Open.** `s1->plt && s1->plt->reloc` (1064-1067) and `versym_section && verneed_section` (1074-1076) paths were not reached without dynamic library imports.
