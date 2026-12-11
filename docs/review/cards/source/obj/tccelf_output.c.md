# source/obj/tccelf_output.c

## `coalesce_split_sections`

- hash: 53c37100e0
- status: draft
- report: coalesce-split-text-drops-function-alignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  It folds every split input section into .text, .data, .rodata or .bss, moving bytes, relocations and symbols.

**Needs.**
1. Each input starts at an offset that satisfies its own alignment, and the output section is aligned at least as much.
2. Each relocation of an input moves to the target with r_offset (and RELA addend) rebased.
3. Each symbol in a folded section gets the base added and the target's new index; other symbols are renumbered.
4. sh_num, sh_info, section->reloc and the name hash agree after the table is compacted.
5. The bytes at [base, base+size) are the input's, whether in memory, deferred or spilled; NOBITS gets size only.
6. The reserved sizes cover what is appended later (padding, hot-text block, veneers).
7. Only sections whose identity nothing else needs are folded (type, exec flag, user data sections).
8. Label addresses, jump tables and DWARF (hidden entries) follow their section.
9. A read failure makes the link fail.
10. Arrays indexed by section number cover every section that can be a merge input.

**Checked by.**
1. Data: 954, 963-965. Text: NOTHING for sh_addralign > 4 (line 956 forces 4; see the report). 959 likewise.
2. 987-991, 1007-1011.
3. 1072-1078.
4. 1064-1088; 1044-1055 for emptied reloc sections.
5. 1163-1180, 1318-1323, split_bytes_in_memory 830-835.
6. 901, 1110-1113, 1193.
7. split_section_target 758, 769, 790-793.
8. 1070-1075 (section and local symbols).
9. 1004, 1175, 1198; caller at 1359.
10. 865, 1072.

**Tried.**
- 1: out/falign.c and out/asmalign.c: o0 (the report). out/secdata.c (aligned .data../.bss../.rodata..): same.
- 2, 3, 8: out/labels.c (&&label table, switch, function pointer table, string table): same. Attacked, not guarded.
- 5, 7: out/secdata.c: same.

**Open.**
- Not run by any program: --hot-text (923-935, 946, 957-961, 970), link_arena (1035-1041, 1096-1102), dropped reloc
  sections (1050-1053), deferred chunks (1171-1176), non-empty prior .text in the spill (1132-1136), error paths.
  The judge links one user object and cannot pass linker options.
- RELA (x86_64) path, -g/DWARF, shared-library output and .dynsym were not tried.
- Section counts at or above SHN_LORESERVE were not examined.
- The error path at 1176 leaves the remaining inputs unfreed; the link fails anyway.

## `elf_output_file`

- hash: ab07f26ab8
- status: draft
- report: weak-undefined-call-gets-plt-address.md, constructor-destructor-priority-rejected.md, weak-undefined-called-function-gets-plt-address.md
  tccelf_layout__sort_sections/orphan-code-section-placed-in-ram-out-of-branch-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Runs the link steps (runtime, GC, GOT/PLT, layout, symbol and section relocation) and writes the image to `filename`; returns the writer's result or -1.

**Needs.**
1. COMMON symbols from every loaded object are in .bss, suitably aligned, before sizes are fixed.
2. Linker-provided bounds (`__start_X`, `__stop_X`, `__init_array_end`, `_etext`) match the final section contents, after GC and coalescing.
3. A weak undefined symbol that nothing can supply is 0 everywhere, and no PLT entry is made for it.
4. Every GOT/PLT slot that code reads at run time is filled (or has a loader that fills it).
5. Every section and relocation is complete before layout: split sections folded, veneers sized.
6. Every direct branch reaches its target, including into sections the script does not name.
7. For `AT>` sections, the load addresses agree with what the startup code copies.
8. Symbols are relocated before section relocations and GOT fill; an error stops before writing.
9. Errors found after `relocate_syms` (relocation overflow) do not leave an output file.

**Checked by.**
1. 1319 (for aggressive GC, lazy loading at 1336-1338 comes later: NOTHING, not run).
2. NOTHING in this function: 1319 sets them before 1344 and 1359 change section contents.
3. NOTHING (1389/1432 take the dynamic path with no DLL loaded): report.
4. 1601/1603 fill local entries; imports in a bare-metal ELF with no loader: NOTHING.
5. 1359, 1366-1368, 1465, 1513.
6. 1366-1367, only under a script; orphan code sections: NOTHING.
7. 1534-1561.
8. 1579-1589.
9. `tccelf_output.c: tcc_write_elf_file` / `tcc_output_elf` (lines 83, 247).

**Tried.**
- 1: `out/common.c` (-fcommon, aligned 64/256): the values and alignments printed before its weak call matched; the
  weak call then faults (o0), weak-undefined-call-gets-plt-address.md.
- 2: `out/ss.c`, `out/table.c`: `__start_`/`__stop_` counts were right for read-only and writable custom sections under --gc-sections (table.c judged unclean only for host ordering).
- 3: `out/weakfn.c`, `out/probe.c` o0 (report); `out/weakobj.c`, `out/weakptr.c` (no call) same.
- 4: no separate attack beyond 3.
- 6: `out/nm.c` (functions in `.mytext` and `hot_code`): link error "can't relocate value ... (branch out of range)". Judged `error`; filed at verification as
  tccelf_layout__sort_sections/orphan-code-section-placed-in-ram-out-of-branch-range.md.
- 7: `out/align.c` (.data aligned 1024/4096): same.

**Open.**
- `out/nm.c`: orphan code sections are placed in RAM, out of branch range of flash; the placement is in `layout_sections`, and the veneer step does not cover it. Worth a separate look.
- `out/ss.c` (o0): writable orphan section `rwset` reads 0, because it lies after `__data_end__` and boot.S does not copy it. `.got` lies there too. A property of the test linker script: GNU ld with the same script also puts `rwset` at 0x80000000 outside
  `__data_start__..__data_end__` (checked at verification), so no report.
- `out/ctor.c` (`error`): `constructor(101)` is rejected by the front end ("')' expected"); not this function; filed at
  verification as constructor-destructor-priority-rejected.md (`out/ctor_prio.c`). `out/table.c`: unclean (hosts disagree).
- Not run: aggressive GC, YAFF, shared library, `-static` under the judge, non-script link, error paths (see the judge's unrun lines: 1328-1329, 1336-1338, 1443, 1454-1460).

## `gc_sections`

- hash: f23e064440
- status: draft
- report: weak-undefined-called-function-has-nonzero-address.md, pragma-option-g-crashes-in-tcc-debug-end.md, orphan-code-section-placed-in-ram-branch-out-of-range.md, weak-undefined-called-function-gets-plt-address.md, orphan-code-section-placed-in-ram-out-of-branch-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Marks the sections reachable from roots through relocations, empties the other SHF_ALLOC sections, tombstones
their symbols and makes undefined symbols that no remaining relocation names weak. (The report above is a side finding
in `build_got_entries`, not a fault of this function.)

**Needs.**
1. Every section the runtime reaches without a relocation is a root (init/fini arrays, vectors, notes, KEEP).
2. The entry point and the startup symbols are roots.
3. Every symbol another module can bind to is a root.
4. Every reference from a live section to another section is a relocation in `rel_head` or `lazy_rels`.
5. A symbol's section at mark time is the section its final definition lives in (linker-defined `__start_X`/`__stop_X`
   and common symbols are already defined; weak/strong and alias resolution is done).
6. Non-allocated sections give no liveness, and nothing the program reads at run time is non-allocated.
7. A collected section's symbols are not used by anything that survives.
8. The four canonical sections stay usable as coalesce targets after being emptied.
9. An undefined symbol is demoted only if nothing left, nor anything added later, needs it defined.
10. A symbol named only by the linker script or a command-line option (not a relocation) keeps its section.

**Checked by.**
1. 445-456 (types and exact names), 458-477 (KEEP); `.init_array.N` depends on KEEP or on the loader's naming.
2. 508-518
3. 520-544 (`elf_sym_is_module_local`, `tcc_dynsym_find`)
4. 558-620 for what is in those lists; that codegen and the assembler always emit one: NOTHING here.
5. `tccelf_output.c`: caller runs `resolve_common_syms` (line 1319, which calls `tcc_add_linker_symbols`) before 1344.
6. 486, 579; the second half: NOTHING.
7. 593-617 (a referenced section is marked), 689-699
8. 664
9. 712-742; later synthetic references (veneers, YAFF writer): NOTHING.
10. NOTHING (only the entry name, 508).

**Tried.**
- 4: `out/asmref.c` (inline asm `bl` to a static, `ldr =sym`), `out/asmsec.c` (file-scope asm sections, `b.w` to a
  static), `out/tail.c` (mutual recursion, static function table, label table): same.
- 1: `out/ctors.c` (constructor, hand-placed `.init_array`/`.fini_array` entries): same.
- 5: `out/startstop.c` (`__start_myreg`/`__stop_myreg` with a const custom section): same. `out/al1.c` (variable and
  function aliases, weak function in a table), also with -rdynamic and -static: same.
- 9: `out/undef.c` (dead references to symbols defined nowhere): links and runs under tcc -O0 (no host verdict). Lines
  740-741 were not shown as run by any judged program.
- 6, 10: not attacked.
- Beside this function (verification): `out/wk.c`, `out/wk4.c`, `out/alias.c` are o0 from the weak-undefined PLT bug
  (report). `out/orph.c`, `out/orph_dd.c`, `out/orph_dot.c`, `out/sect2.c` are o0 because a writable orphan lies
  outside `__data_start__..__data_end__`, which the startup copies; GNU ld lays it out the same way with this script
  (checked with arm-none-eabi-ld), so not a tcc bug. `out/sect.c` (error) is the orphan code placement
  (orphan-code-section-placed-in-ram-branch-out-of-range.md). `out/dbg.c` (error) is
  pragma-option-g-crashes-in-tcc-debug-end.md. `out/undef.c` is rejected (host link fails: undefined symbols).

**Open.**
- The judge links one program with newlib. Not exercised: `lazy_rels` from separate objects (609), shared-library and
  yasld output (542-543, line 540's dynsym branch), `KEEP` of a renamed `..<n>` section, verbose-independent debug
  paths (481-482). Weak coverage for 3 and 9.
- Seen, not this function: `#pragma comment(option, "-g")` makes the compiler segfault in tcc_debug_end (`out/dbg.c`;
  reported at verification: pragma-option-g-crashes-in-tcc-debug-end.md).
- A writable orphan section (`out/orph.c`) reads 0: the test script's copy range, GNU ld does the same (not a bug).
  Code in an orphan `.init_x` section fails with "branch out of range" (`out/sect.c`), also without GC: reported at
  verification (orphan-code-section-placed-in-ram-branch-out-of-range.md).

## `tcc_output_binary`

- hash: b3b1732de2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Writes the SHF_ALLOC non-NOBITS sections of a raw binary image, zero-padding up to each sh_offset.

**Needs.**
1. offsets ascending: sections sorted by sh_offset, so padding never needs to go backwards
2. sh_size bytes exist in memory for the section
3. spill/lazy sections write exactly sh_size bytes

**Checked by.**
1. caller layout (tccelf_layout.c) gives increasing offsets; the loop does not check it
2. NOTHING: fwrite(s->data,1,size) with no clamp to data_allocated (tcc_output_elf clamps at 160); a short section reads past its buffer
3. section_spill_write/section_write_streaming (tccelf.c) get size = sh_size

**Tried.**  Not reachable through the judge: it links ELF for QEMU; binary output (-Wl,--oformat=binary) would not run. Did not run in ia1.c, tw1.c, icf1.c.

**Open.**  unreachable: only caller tcc_write_elf_file (tccelf_output.c:237) takes this branch when output_format is neither ELF nor YAFF, i.e. TCC_OUTPUT_FORMAT_BINARY set only by -Wl,--oformat=binary (libtcc.c:3417); the judge links an ELF that QEMU runs and cannot run a raw image. Whether sh_size > data_allocated can happen for ALLOC sections in binary output stays open; the ELF writer clamps and this one does not.

## `tcc_write_elf_file`

- hash: 3d0676dd42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Opens the output file, dispatches to the COFF/YAFF/ELF/binary writer, checks for write errors and deletes the file on failure.

**Needs.**
1. file closed on every path
2. the half-written file is removed on error
3. writer return value propagates

**Checked by.**
1. line 240-244: fclose on each branch
2. line 247-248
3. line 250

**Tried.**  Two small programs through the judge ran 18 of 25 lines; error paths (221, 241-244, 248) not reached.

**Open.**  Known reports in this file concern other functions. tcc_output_elf's return -1 at line 148/84 still goes through the unlink. fclose is called after a failed fdopen? no: on fdopen failure fd leaks (line 220: fd >= 0 and fdopen NULL, fd never closed); harmless, process exits.

## `reorder_sections`

- hash: dfbd38daf1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Orders sections by sec_order, drops those without sh_name (remembered in priv_sections) and renumbers sh_info and symbol st_shndx through backmap.

**Needs.**
1. sec_order is a permutation of 0..nb_sections-1
2. dropped sections map to 0 so anything referencing them reads as undefined
3. sh_link of kept sections stays valid (links are pointers, not numbers)
4. st_shndx >= nb_sections (reserved) stays unchanged

**Checked by.**
1. caller (tccelf_output.c, layout) builds the permutation
2. line 274
3. Section::link is a pointer, sh_num reassigned at 282
4. line 286 test

**Tried.**  Both judge programs ran all 22 lines with identical output at all levels.

**Open.**  A kept SHT_RELX section whose target (sh_info) was dropped gets sh_info 0: relocations then apply to section 0. Not tried.

## `create_bsd_note_section`

- hash: a77ab8c27e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Creates (or reuses) a BSD ident note section and fills it once.

**Needs.**
1. value fits in the 8-byte name field (including NUL)
2. only compiled for OpenBSD/NetBSD

**Checked by.**
1. NOTHING in the function; callers pass "OpenBSD" (7+NUL) and "NetBSD" (6+NUL), both fit
2. #if TARGETOS_OpenBSD || TARGETOS_NetBSD

**Tried.**  Not compiled on this target (#if TARGETOS_OpenBSD || TARGETOS_NetBSD); did not run.

**Open.**  unreachable: its only calls (tccelf_output.c:1302, 1306) sit under #if TARGETOS_OpenBSD / #if TARGETOS_NetBSD, compiled out of armv8m-tcc (YasOS) and x86_64-tcc (Linux), the judged targets.

## `gc_root_section_name`

- hash: ebc7995675
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a section name exactly equals one of the fixed gc roots.

**Needs.**
1. second-character switch admits the first letter of every root (i f p c d g e A)
2. exact match only: a suffixed name (.init_array.101, .ctors.N) is not a root

**Checked by.**
1. switch at 413 covers all 15 roots
2. NOTHING in this function; the ld-script KEEP and SHT_ checks in gc_sections are the only other protection

**Tried.**  ia1.c: a .init_array.101 pointer in a TU linked with --gc-sections; all levels and hosts agree (constructor ran), so not shown to drop it.

**Open.**  A suffixed .init_array.N section from an object not loaded by name through the earlier rules might be dropped by gc_sections; one program did not fail, not explored further.

## `split_section_target`

- hash: e11b4480b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Names the canonical section (.text/.data/.rodata/.bss) a split input section folds into, or NULL.

**Needs.**
1. only ALLOC sections other than the canonicals fold
2. the name is base followed by '.', data sections only fold when the loader's ".." suffix is present
3. type matches the target and .text inputs are executable
4. *rodata is resolved lazily and consistently

**Checked by.**
1. line 758
2. lines 765, 769
3. lines 790-793
4. lines 781-787 (cached in *rodata)

**Tried.**  tw1.c and ia1.c: 23 of 28 lines ran, same output. Lines 770, 785-786, 791-793 not reached.

**Open.**  A .bss.<x> section named without ".." returns NULL (k != 0 check precedes), consistent with comment. new_section at 786 can grow nb_sections mid-loop; the caller snapshots the count (line 861).

## `hot_text_listed`

- hash: e60a0b9b83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when s is a per-function executable .text.<name> section whose name is in the hot list.

**Needs.**
1. only .text.<fn> executable sections
2. numbered split sections (.text..N) excluded

**Checked by.**
1. line 820
2. line 820 (name[6]=='.')

**Tried.**  Line 822 never ran (no hot list given).

**Open.**  Matching by tcc_name_list_has_unnumbered in tccelf_load.c was not reviewed here.

## `split_bytes_in_memory`

- hash: ba40b6b779
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns how many bytes of a split input from offset 0 are held in s->data.

**Needs.**
1. 0 if no data
2. never more than data_allocated or data_offset

**Checked by.**
1. line 832
2. line 834

**Tried.**  Ran 4 of 4 lines in both programs.

**Open.**  With data_bias nonzero (spilled text) data_allocated counts from bias 0 while the data pointer is offset; split sections use their own data so not affected.

## `yaff_merge_yasc_errname`

- hash: 28944f78b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Moves the yasc error-name records to the end of .rodata and defines the __start_/__stop_ symbols there, then removes the section from the layout.

**Needs.**
1. rodata alignment and size grow consistently (section_add)
2. sec bytes materialized before the copy
3. both symbols exist afterwards, local, with the rodata index
4. rodata_section materialized, also when size is 0 (start read from data_offset)

**Checked by.**
1. line 1223
2. line 1218
3. lines 1230-1251
4. line 1222 only inside size != 0; the size == 0 branch reads data_offset, no copy needed

**Tried.**  Never ran: only for YAFF output (tccelf_output.c:1326, output_format == YAFF), and the judge links ELF.

**Open.**  unreachable: only caller tccelf_output.c:1329 under output_format == TCC_OUTPUT_FORMAT_YAFF (set by -Wl,--oformat=yaff, libtcc.c:3422, or the YasOS driver default tcc.c:463); the judge refuses YAFF output by design (links ELF for QEMU). For size==0 the symbols point at rodata data_offset without alignment; harmless as the range is empty.

## `alloc_sec_names`

- hash: aab5718a30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Creates .shstrtab and gives a name offset to every section that is kept (nonempty, ALLOC, or any section for objects).

**Needs.**
1. new_section may reallocate s1->sections: the loop reads nb_sections after creation (it does, after line 1636)
2. sections without sh_name are later dropped by reorder_sections
3. sh_size set for objects

**Checked by.**
1. order of lines 1636-1638
2. line 1643 + reorder_sections 267
3. line 1642

**Tried.**  Ran 11 of 11 lines in both programs.

**Open.**  A non-ALLOC empty section with a nonzero sh_size set elsewhere is kept: fine.

## `text_window_spill`

- hash: c6d802ff35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes the finished prefix of .text to the spill file and keeps only a fresh 4080-byte window in memory.

**Needs.**
1. only while compiling an object with function sections, at a function boundary in .text
2. the new window starts at data_offset (data_bias == to) so that later offsets index t->data unchanged
3. spilled bytes can be read back (text_window_bytes/unspill_all)
4. every later reader/patcher of offsets below data_bias goes through those or unspills first

**Checked by.**
1. line 1674
2. lines 1691-1693
3. pieces list 1687
4. NOTHING here: callers patching earlier text (relocation fixups, inline emit.c:85) unspill; others not checked

**Tried.**  Judge builds executables, so text_split_pending (OBJ only) never holds: lines 1676-1693 not reached in tw1.c (120 functions).

**Open.**  Not run at all. Bytes patched below data_bias after spill (e.g. late rewrites of an earlier function, literal pool or call patching) would be lost; emit.c:85 covers one path. Reaching it needs -c -ffunction-sections with >16K text, not available through the judge.

## `text_window_bytes`

- hash: 3ddf7924dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a pointer to SIZE bytes of SEC at OFF, assembling them from spill file pieces plus the window when needed.

**Needs.**
1. non-text or off >= data_bias reads straight from memory
2. a straddling range is the union of pieces and window, with no holes
3. size == 0 allocates 1 byte
4. a range beyond data_offset is not requested

**Checked by.**
1. line 1702
2. loop 1705-1712 and memcpy 1713-1714 (pieces are contiguous from 0)
3. line 1704
4. NOTHING (caller icf.c passes function sizes)

**Tried.**  icf1.c (verifier: three identical static functions, so ICF compares bodies, icf.c:302) ran 4 of 14 lines: the in-memory path (1702); the spill-file assembly (1704-1715) needs spilled text (-c -ffunction-sections, >16K), not available through the judge. Same at all levels.

**Open.**  A range that begins in memory (off >= bias) but reads past data_allocated is not clamped; callers' responsibility.

## `text_window_unspill_all`

- hash: 24c44ea888
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads all spilled pieces back into one full .text buffer and clears the window state.

**Needs.**
1. pieces plus window cover [0, data_allocated)
2. data_allocated is the full size from 0 (= to + cap at spill time, grown by section_realloc)
3. old window block freed via data + bias
4. text_window_done set so no spill happens again

**Checked by.**
1. spill appends adjacent pieces
2. line 1693 and section_realloc
3. line 1732
4. line 1721

**Tried.**  Lines 1724-1737 not run (no spilled text in judge programs).

**Open.**  If section_realloc moved the window, data + b is the block start only if realloc keeps the bias scheme; not checked.

## `split_pad_note`

- hash: 1e2798ef5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Inserts offset OFF into the sorted array split_pads (growing it), keeping address order.

**Needs.**  1. the array has room (cap doubles when full)
2. entries below it stay sorted (insertion shifts larger ones up)
3. OFF is the offset of a real 2-byte alignment pad that precedes a function starting at OFF+2

**Checked by.**  1. lines 1744-1748 (realloc: cap*2, tcc_realloc aborts on OOM).
2. lines 1750-1755 (insertion sort step).
3. source/backend/generators/function.c: gen_function (line 999, ind&3 with text_split_pending, then section_add(...,4) emits exactly the 2 filler bytes); split_pads_erased for the erase filler.

**Tried.**  Read the insertion loop and the two callers. Compiled out/q1.c, out/q2.c with armv8m-tcc -O0/-O1/-O2 -ffunction-sections -c (not through the judge). Verification: `judge: tir` mode compiles objects with -ffunction-sections, so the split path does run there: the line counts of p1.c (taken with lines_run_many; a tirdiff verdict prints none) are split_pad_note 8/10, split_is_pad 10/10, split_cmp_addr 3/3, split_pads_free 5/5, elf_output_obj 20/21, tcc_output_file 11/26. p1.c's tirdiff is in main at -O2/-Os: the C build folded a(1) through a's known body, which an IR file cannot know (not a bug). The per-function sections had exactly the instruction bytes and trailing pad trimmed; no stale bytes.

**Open.**  The judge reaches this code only in `judge: tir` mode (line counts not shown for a tirdiff verdict). Duplicate offsets are not rejected (harmless: binary search still finds one).

## `split_pads_erased`

- hash: 5e0f3c4ee6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  After .text lost [START,START+SIZE) with the tail moving down by SHIFT, shifts the pads at/after START+SIZE down, drops pads overlapping the erased range, and notes the 2-byte filler left at START when SIZE-SHIFT==2.

**Needs.**  1. every pad p is classified exactly: after the range (shifted), wholly before (kept), else inside/straddling (dropped)
2. order stays sorted after compaction
3. the 2-byte filler (when SIZE-SHIFT==2) lies at [START,START+2), i.e. the memmove in erase_section_range moves the tail to START+SIZE-SHIFT=START+2
4. a filler of SIZE-SHIFT other than 2 (unit>4 or SIZE-SHIFT 4,6..) needs no pad entry: it stays as dead bytes in the preceding function's range
5. called before the memmove while text_split_pending is set, and only for text_section

**Checked by.**  1. lines 1766-1769.
2. both branches keep relative order; the final split_pad_note inserts sorted.
3. source/frontend/gen/inline/emit.c: erase_section_range lines 83, 88-93 (tail_offset-shift).
4. NOTHING (dead filler is left unmarked; it ends up as extra trailing bytes of the previous function's section, harmless).
5. emit.c lines 82-83.

**Tried.**  e3.c (verification, `judge: tir`; late-reopt functions reading never-written statics are erased and re-emitted under -ffunction-sections): split_pads_erased 9 of 12 lines ran (lines_run_many); verdict tirdiff only in main (calls folded through known callee bodies, not a bug). Compiled q1.c/q2.c at -O1/-O2 with interleaved erased statics (sizes 2 and 0 mod 4): sections sizes tight and disassembly clean, symbols and code correct. Reasoned the filler case: erased body 4m+2 followed by its pad gives pads at START and START+2, the previous function range [.., START+4) loses 2 for the pad at START+2 and keeps the 2 stale filler bytes (dead, not a miscompile).

**Open.**  Condition 4: bytes of stale code remain in the previous function's .text.<f> section after an erase with unit>4 or filler>2; only size, not behaviour. Not provable as wrong with the judge (unreachable).

## `split_is_pad`

- hash: 7929ae0e98
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Binary search: 1 when OFF is in split_pads.

**Needs.**  1. split_pads sorted ascending (no duplicates needed)
2. nb_split_pads may be 0 (hi=-1, returns 0)

**Checked by.**  1. split_pad_note insertion and split_pads_erased compaction keep order.
2. line 1778-1779.

**Tried.**  Read; callers pass starts[r+1]-2 only when size>=2.

**Open.**  nothing

## `split_cmp_addr`

- hash: 684032f7e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Three-way comparison of two addr_t for qsort.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Trivial.

**Open.**  nothing

## `split_pads_free`

- hash: 4c45a3e4c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the pad array and zeros pointer and counters.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Trivial. libtcc.c:2767 frees the array on error without zeroing counts, outside this function.

**Open.**  nothing

## `elf_output_obj`

- hash: 02e77e4c70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes the object: adds EABI attributes, unspills .text, splits it per function when pending, lays out sections and writes the ELF.

**Needs.**  none beyond the types (callees: split pending flag implies split_pads valid; pad array freed by split_text_by_function on every path)

**Checked by.**  split_text_by_function frees the pads on both of its exits (lines 1838, 1933). When text_split_pending is 0 the pads were never created.

**Tried.**  Read; q1/q2 objects were written and read back with readelf/objdump.

**Open.**  Compile paths that fail before elf_output_obj free split_pads at libtcc.c:2767.

## `tcc_output_file`

- hash: 0fca7e488a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Driver entry: releases the hot arena for links, runs cross-unit checks, dispatches to the object or linked writer and records bench time.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Read; trivial dispatch. Early `return -1` on typesig/taint errors skips bench accounting only.

**Open.**  nothing
