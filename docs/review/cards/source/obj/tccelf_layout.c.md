# source/obj/tccelf_layout.c

## `layout_sections`

- hash: aff557817f
- status: draft
- report: phdr-count-short-on-alternating-memory-regions.md, const-array-in-named-section-made-writable.md, const-array-named-section-made-writable.md
  tccelf_layout__sort_sections/orphan-code-section-placed-in-ram-out-of-branch-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Gives every section its file offset and address in `sec_order` order and fills `d->phdr` (PT_LOADs, then
note, dynamic, eh_frame, relro, interp, phdr).

**Needs.**
1. `d->phdr` has room for every header written.
2. An orphan section goes to a memory region that fits its attributes (code and read-only data to FLASH).
3. Addresses given to sections do not overlap what script symbols hand to heap and stack.
4. Rounding `sh_size` up to the alignment does not change what the program sees (`__stop_X`, init arrays).
5. `sh_addralign` is not 0 (line 823 would make the mask all ones).
6. Every allocated section with contents lies inside a PT_LOAD, TLS included.
7. The first PT_LOAD's `p_vaddr = base` only when its section starts in the region `base` came from.
8. `p_filesz` ends at the last section with file contents.
9. PT_LOAD flags and alignment satisfy every section in the segment.

**Checked by.**
1. Lines 709-717, 719: insufficient for region changes (report).
2. NOTHING (lines 835-871 do nothing when `ld_idx < 0`).
3. NOTHING in this function (script symbols are computed in tccld.c, not read).
4. NOTHING (line 903).
5. NOTHING here.
6. NOTHING for TLS (line 919 turns the PT_LOAD into PT_TLS).
7. Line 926 (`cur_mr == 0`); an orphan or explicit first section was not tried.
8. Lines 942, 963, 971.
9. Lines 652-653, 905-916.

**Tried.**
- 1: `out/phnum.c` (alt4.ld) o0 and `out/altmr.c` (alt.ld) `error` (linker segfault): report
  phdr-count-short-on-alternating-memory-regions.md.
- 2: `out/orphcode.c`, a function in section `mycode`, mps2 script: judged `error`, link error `branch out of range`
  (it is placed in RAM; GNU ld puts it in FLASH after `.text`). Filed at verification as
  tccelf_layout__sort_sections/orphan-code-section-placed-in-ram-out-of-branch-range.md.
- 2: `out/orphro.c` and `out/constscalar.c` (a const *array* in `mytab`): o0, the section is made writable by the front
  end: report const-array-in-named-section-made-writable.md.
- 3: `out/heapro.c`, asm read-only orphan, then a 20000-byte malloc fill: `same`.
- 4: `out/startstop.c`, `__stop_mys - __start_mys` of a 3-byte aligned(8) object: 3, as hosts. Its second line differs
  (`w = 0`, writable orphan after `__data_end__`), but gcc's linker also leaves it past `__data_end__`: not reported.
- 4: `out/align.c`, aligned data/bss/rodata, constructors, destructor: same.
- 5, 6: not run (`_Thread_local` is an open report).

**Open.**  YAFF, DLL, PT_INTERP/PT_PHDR, TLS, explicit-address and x86_64 `linux_layout` paths never ran (judge: 120
of 161 lines). `out/heapcode.c` (orphan code called through a pointer) was unclean under ASan and not rerun.

## `sort_sections`

- hash: 4a8d7601ac
- status: draft
- report: const-array-makes-named-section-writable.md, orphan-code-section-placed-in-ram-out-of-branch-range.md, const-array-named-section-made-writable.md
  tccelf_output__elf_output_file/constructor-destructor-priority-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.** Orders the output sections (by default class, or by linker-script output section and pattern), fills
`sec_order` and the per-slot segment flags, sets `d->shnum`, and returns the number of PT_LOAD headers wanted.

**Needs.**
1. Each section 1..n-1 gets exactly one slot, and every class indexes inside `count`.
2. Allocated sections of a script output section are contiguous, in script order, then in pattern/SORT order.
3. An orphan goes where its attributes allow: code and constants in loaded (FLASH) memory, within branch range.
4. A writable orphan with file contents never follows NOBITS inside one PT_LOAD.
5. The section flags it reads (WRITE, EXEC) describe the objects in the section.
6. The returned count is at least the number of PT_LOADs `layout_sections` creates.
7. `.got` (file-backed) does not follow `.bss` when there is no script.
8. RELRO sections are recognised for PT_GNU_RELRO.

**Checked by.**
1. 608-622 (counting sort; max_k tracked at 601-602).
2. 564-584, 626-627 (`ld_order_within_output_sections`); more than 32 output sections are merged by 582-583.
3. NOTHING (592-596 puts every non-writable orphan after all script sections, that is, in the last region, RAM).
4. 586-591 when `data_os >= 0`; NOTHING when it is -1.
5. NOTHING here; `alloc.c:999` gets it wrong for const arrays (the report above).
6. `layout_sections` adds regions-1 and 2 per explicit address; NOTHING for a script that alternates regions.
7. 499 on x86_64 only; NOTHING on ARM (class 0x70 is shared with `.bss`).
8. NOTHING: 539 marks class 0x140, but 648 tests 0x240, which no code produces.

**Tried.**
3. out/orphan_code_call.c (direct call to a function in section "mycode"): tcc -O0 fails to link, "branch out of range";
   judge verdict `error`; filed at verification as orphan-code-section-placed-in-ram-out-of-branch-range.md (out/a.c
   hits it too). GNU ld with the same script (out/ld/o.elf) puts `mycode` in FLASH after
   `.text`. Constant orphans also land in RAM with a RAM load address (readelf of out/orphan_data_startstop.c): it runs
   under QEMU, but a FLASH boot would not have them. A const scalar orphan sits below `__heap_start__` (out/g.c).
4. Not run: the judge's libraries always give `data_os >= 0`.
5. out/const_array_section.c and out/d.c: `o0` (report const-array-makes-named-section-writable.md).
6. Not run: the judge's script has one FLASH-to-RAM switch.
7. Not run: the judge always links with a script.
8. readelf only: the PT_GNU_RELRO header of the linked test is all zeros.

**Open.**
- Weak: no program got a `same` verdict, so there are no line counts. a.c stopped at the link error of item 3, b.c is
  `error` on constructor priority syntax (tccelf_output__elf_output_file/constructor-destructor-priority-rejected.md),
  c.c was unclean on the host, g.c rejected (host link).
- out/orphan_data_startstop.c is judged `o0` (a writable orphan reads 0) but is not filed: GNU ld also leaves such an
  orphan outside `__data_start__..__data_end__` with its load address in FLASH, so this follows from the test script
  and startup code. That GNU result was seen in the headers of out/ld/o.elf, not by running it.
- Items 4, 6, 7, 8, TLS, NetBSD, non-ELF output formats and scripts with more than 32 output sections were not attacked.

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
