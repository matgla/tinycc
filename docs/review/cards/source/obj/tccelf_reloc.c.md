# source/obj/tccelf_reloc.c

## `add_reloc_patch`

- hash: 6e2550f229
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Appends an (offset, value) pair to the section's growable patch arrays.
**Needs.**
1. `s` is non-NULL (section_aux allocates the aux).
2. The two arrays and the counters stay in step (both reallocated together, same size).
3. `new_alloc * sizeof` does not overflow.
**Checked by.**  1: only caller relocate_sections (line 173) passes the section `s` it already dereferenced. 2: lines 110-112. 3: NOTHING (needs > 2^29 debug relocations on a section; not reachable).
**Tried.**  out/g1.c (`#pragma comment(option, "-g")`) crashes tcc, the known docs/bugs/pragma-option-g-crashes-in-tcc-debug-end.md. Rework 2026-12-10: rw1.c with `// flags: -g` (the debug sections of the program's object are loaded lazily at the link) judged `same`, 11 of 11 lines.
**Open.**  tcc_realloc failure is assumed to abort. Patches are stored but this file never applies them (consumer not in the group).

## `free_reloc_patches`

- hash: 697ebdedbf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees both patch arrays and zeroes counters; no-op when there is no aux.
**Needs.**  none beyond the types.
**Checked by.**  Lines 124-131. Reads `s->aux` directly, not section_aux, so no allocation.
**Tried.**  Ran in the ctor.c program (10 of 10 lines).
**Open.**  nothing.

## `relocate_sections`

- hash: 229ed1c565
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For each relocation section, relocates its target section (unless it is the GOT in a dynamic link or a suppressed ARM exidx), then rebases an allocated relocation table by the target's address.
**Needs.**
1. `sr->sh_info` is a valid section index.
2. Every allocated relocation table is rebased exactly once, after relocate_section has used the unrebased offsets.
3. A skipped section (exidx) does not need its table rebased.
4. GOT relocations are kept for the dynamic loader, not applied, in dynamic links.
**Checked by.**  1: NOTHING (set by the loader of relocation sections, new_section/put_elf_reloc). 2: lines 261, 264-268, order in the loop. 3: line 254 `continue` skips both; exidx lost SHF_ALLOC, and a non-ALLOC sr is not rebased anyway only when sr also lacks ALLOC, which set_sec_sizes ties to the target (not verified). 4: line 258.
**Tried.**  ctor.c ran 13 of 13 lines at -O0 and levels: same.
**Open.**  3 (sr keeps ALLOC while exidx loses it) not tried; no way from C programs under the judge. #ifdef ELF_OBJ_ONLY path not examined.

## `build_got`

- hash: 7aa1843b95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Creates .got with reserved header slots and the _GLOBAL_OFFSET_TABLE_ symbol; returns its index.
**Needs.**
1. Called once per link (a second call creates a second .got).
2. On YASOS the reserved size covers slot index 3 ([R9,#24]).
**Checked by.**  1: only caller tccelf_output.c:1423, under the dynamic-section branch. 2: line 359 gives >= 4*PTR_SIZE*2 = 32 bytes with PTR_SIZE 4, i.e. 8-byte entries as sh_entsize=8 says, so slot 3 is at byte 24.
**Tried.**  Ran in ctor.c (5 of 5): same.
**Open.**  Whether the non-YASOS branch (3 entries) matches layouts that read it; not this target.

## `set_global_sym`

- hash: f29419ab35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Defines (or updates) a global (or local if name NULL) NOTYPE symbol in symtab: in `sec` at `offs` (-1 = current end), else absolute, or undefined if name and offs == 0.
**Needs.**
1. offs == -1 is the only sentinel; `shn` is chosen before it is replaced (fine as sec non-NULL).
2. A section-less value 0 with a name means UNDEF; callers must not want an absolute 0.
**Checked by.**  1: lines 631-633. 2: callers: tccelf_ld.c uses set_elf_sym directly to avoid it; libtcc.c:3202 (tcc_add_symbol) with val 0 gets UNDEF, which is the documented behaviour of the quirk.
**Tried.**  Not reached by ctor.c or rw1.c (set_default_linker_sym lines 652-653 did not run). Rework 2026-12-10: a program defining `int __preinit_array_end = 7;` (tcc_run -O1, not kept) links and prints 7, then HardFaults in the startup's preinit walk: the name is reserved (C11 7.1.3).
**Open.**  unreachable: the judged callers are tccelf_reloc.c:652 (set_default_linker_sym, only when the program itself defines a boundary symbol `_etext`/`_edata`/`_end`/`__(pre)init_array_start|end`, all reserved identifiers: undefined behaviour), :701 (tcc_add_bcheck, only with -b, which the judge refuses), :737/:803 (put_ptr/tcc_add_btstub: backtrace, see put_ptr); libtcc.c:3202 (tcc_add_symbol, libtcc API only, no caller in source/), tccelf.c:90 (PE), :1224/:1228 (OpenBSD, RISC-V) are compiled out. tcc_add_symbol(s, "x", 0) yields an undefined symbol; not testable by a C program.

## `set_default_linker_sym`

- hash: dfefb2d1c2
- status: draft
- report: ld-boundary-names-override-user-definitions.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives a boundary symbol a hidden default definition unless a linker script assigns it; if an input already defines it, redefines it through set_global_sym.
**Needs.**
1. A name that an input object defines must keep the input's value.
2. A script assignment wins.
3. `sec` non-NULL or offs meaningful (callers always pass a section).
**Checked by.**  1: NOTHING; lines 650-653 redefine the input's symbol (known report). 2: line 647. 3: callers in add_init_array_defines and line 1215 pass sections.
**Tried.**  ctor.c: 9 of 11 lines, same. 1 is the open report, not reproduced.
**Open.**  Whether 650-653 is also hit with input-defined `__init_array_start` in an object (covered by the report).

## `add_init_array_defines`

- hash: f9a60ec2c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Defines `__X_start` / `__X_end` for an init/fini array: section start and data_offset if the section exists and is allocated, else both at text offset 0.
**Needs.**
1. Must run after the section is filled (end_offset = data_offset).
2. Name length < 1024 (fixed names).
3. A section that lost SHF_ALLOC counts as empty.
**Checked by.**  1: caller order at line 1231-1233 (after sections are filled, per its comment). 2: callers pass three literals. 3: line 667.
**Tried.**  ctor.c 11 of 11 lines: same.
**Open.**  Section data_offset vs size after garbage collection (data_offset 0 → empty) not tried.

## `add_array`

- hash: 991d2febf9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a pointer slot with a data relocation to symbol `c` in .init_array or .fini_array, creating the section and setting its flags and type.
**Needs.**
1. `sec` is ".init_array" or ".fini_array" (sec[1] picks the type).
2. The relocation offset is the slot just added.
3. Flags reset to RELRO each call do not lose a needed flag.
**Checked by.**  1: two callers in function.c:1046,1048. 2: line 688 uses the old data_offset before the add at 689. 3: NOTHING (assignment, not OR; section is created ALLOC|RELRO-equivalent by find_section, harmless).
**Tried.**  ctor.c 7 of 7 lines: same, output correct for two constructors.
**Open.**  A user section named `.init_array` with SHF_WRITE input merged earlier would lose flags (not tried).

## `tcc_add_bcheck`

- hash: 69f29afded
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  With -b, ends the .bounds table with a zero word and names its start __bound_globals (Thumb).
**Needs.**
1. Runs once, after all globals have been recorded.
2. The symbol is defined at the section start (offset 0).
**Checked by.**  1: caller in the link path (line 1064, once per link). 2: line 701.
**Tried.**  Lines 697 and 701 did not run (no -b). Not tried: -b changes the compiled code at every level, outside what the judge targets.
**Open.**  Linking two units with -b: both units' tables are concatenated, with only one terminator (fine: the terminator goes at link end).

## `set_local_sym`

- hash: 392d9887ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  If the symbol exists, turns it local and gives it section and value; otherwise does nothing.
**Needs.**  none beyond the types (the no-op case is safe because the stub's compile defines the symbol).
**Checked by.**  Line 711.
**Tried.**  Rework 2026-12-10: rw2.c (`// flags: -ftest-coverage`): the coverage compiler ran 8 of 8 lines (review_pipeline.lines_run_many, called directly: the judge prints no line counts for an `error` verdict); the link then fails, see tcc_tcov_add_file.
**Open.**  The tcc_add_btstub caller (backtrace): unreachable, see put_ptr.

## `put_ptr`

- hash: ccbe57dda6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds an anonymous local symbol at (section, offs) and a pointer slot in .data relocated to it.
**Needs.**
1. offs == -1 means section end (done in set_global_sym).
2. The relocation points at the slot added next.
**Checked by.**  1: set_global_sym line 632 (int -1 sign-extends to addr_t -1 on a 32-bit target). 2: line 739 before 740.
**Tried.**  Did not run (backtrace only; `-bt` is an invalid option, checked in verification). Rework 2026-12-10: rw1.c (-g) and rw3.c under x86_64-tcc (coverage compiler) did not run it.
**Open.**  unreachable: only caller tcc_add_btstub (tccelf_reloc.c:1112), behind s1->do_backtrace, which the option parser never sets (TCC_OPTION_bt is declared, libtcc.c:3545, but has no case) and tccdbg.c:718 sets only for -g with TCC_OUTPUT_MEMORY (-run), which no judge build uses; on armv8m it is also inside tcc_add_runtime's `!nostdlib` block, and the QEMU harness links with -nostdlib (qemu/mps2-an505/Makefile:92).

## `tcc_tcov_add_file`

- hash: 512a0e5993
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  With coverage on, appends the .tcov file name to tcov_section (deleting an old file), compiles a destructor stub that stores the data, and localises ___tcov_data.
**Needs.**
1. getcwd must succeed, else `wd` is read uninitialised.
2. The name fits (CString grows; the section grows through section_ptr_add).
3. The first word of the section holds its final size.
**Checked by.**  1: NOTHING (return value ignored; a cwd longer than 1024 chars or a removed cwd gives ERANGE/ENOENT and wd is indeterminate). 2: dynamic. 3: line 837 after the append at 836, but the name appended at 847 grows the section afterwards, so the stored word is the size before the name.
**Tried.**  Rework 2026-12-10: rw2.c (`// flags: -ftest-coverage`) judged `error`: `undefined symbol '__store_test_coverage'` at the link, at every level; the coverage compiler ran 17 of 19 lines (lines_run_many called directly), 844-845 (an absolute file name) did not run. The unresolved symbol is the destructor this function compiles in: lib/tcov.c is not in the armv8m runtime (lib/Makefile:82 OBJ-armv8m has no tcov.o; tcov.c needs open/write).
**Open.**  1 is a real unchecked error path; no program under the judge reaches it. Whether the runtime reads word 0 as a size and whether 3 is intended is unknown (lib/tcov.c not read). -ftest-coverage on armv8m-tcc cannot link (no runtime), like -b; whether tcc should refuse the option there is a configuration question, not filed.

## `tccelf_add_crtbegin`

- hash: e1d0beffc5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds the target OS's startup objects (crt1/crti etc.), by OS.
**Needs.**  none beyond the types.
**Checked by.**  Per-OS branches; default branch adds crt1 only for non-DLL, crti always, matched by crtn in add_crtend.
**Tried.**  Not under the ARM judge (the QEMU harness links with -nostdlib). Rework 2026-12-10: rw3.c under x86_64-tcc (review_pipeline.lines_run_many with the x86_64 coverage compiler, which links as tcc_run_x86 does, without -nostdlib): 5 of 5 lines (crt1.o, crti.o branch); tcc_run_x86 -O1 printed `10 17` as the hosts.
**Open.**  nothing.

## `tccelf_add_crtend`

- hash: dd3a726864
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds the target OS's end objects (crtn etc.).
**Needs.**  none beyond the types.
**Checked by.**  Pairs with add_crtbegin by branch; Linux default crti/crtn match.
**Tried.**  Not under the ARM judge (-nostdlib). Rework 2026-12-10: rw3.c under x86_64-tcc (as tccelf_add_crtbegin): 3 of 3 lines (crtn.o); output `10 17` as the hosts.
**Open.**  nothing.

## `tccelf_get_fp_lib_name`

- hash: b9a033c702
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps float ABI and FPU type to the FP support library base name: NULL for hard float, "softfp" for soft/unknown, otherwise vfpv4sp / rp2350fp / vfpv5dp.
**Needs.**
1. Each FPU enum has the library matching its precision.
2. Unlisted FPUs (VFP, VFPV3, NONE, AUTO) falling to softfp is safe.
**Checked by.**  1: switch lines 953-965. 2: line 971; softfp has no FPU instructions, so linking it is always correct, only slower.
**Tried.**  4 of 16 lines ran (soft path): same. Library choice is not visible in program output.
**Open.**  VFPV4 (maybe with hardware double) maps to the single-precision library; may be intended.

## `tccelf_arm_fp_lib_is_shared`

- hash: e342de7592
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the __aeabi_ runtime is bound as a shared object: never with -static, always for -mfp-lib=shared, never for static, else only the YasOS native compiler.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  Every linked program (a2.c, a4.c: same) runs it, 5/8 lines: the judge's static/soft-float link takes the `static_link` or default branch; lines 997-1001 (-mfp-lib=shared/static) not run.

**Open.**  -mfp-lib=shared/static branches (997-1001) not exercised.

## `tccelf_add_arm_fp_lib`

- hash: 8037815e74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds the FP runtime selected by tccelf_get_fp_lib_name: nothing for hard float, tcc_add_library for shared, else fp/libNAME.a through tcc_add_dll.

**Needs.**  1. fp_lib_is_shared agrees with tccyaff.c's use of it (same answer in both places).
2. fp_path (64 bytes) holds the name; names are the fixed set from tccelf_get_fp_lib_name.

**Checked by.**  1. both call tccelf_arm_fp_lib_is_shared(s1), same inputs.
2. snprintf truncates; fixed names are short (max "fp/libvfpv4sp.a").

**Tried.**  a2.c, a4.c: same, 8/15 lines (the static archive path); the hard-float return (1014-1016) and the shared-library path (1024-1027) not run.

**Open.**  hard-float and shared-library paths not exercised.

## `tcc_yasc_check_error_names`

- hash: b7f3809b38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reads the yasc error-name records from the section, drops duplicates and reports a name with two values or two names with one value (when one is auto-valued).

**Needs.**  1. Records are well formed (len bytes + NUL, padded to 4).
2. Duplicate means equal value, len and name.
3. r[] outlives use: points into sec->data, freed after the check.

**Checked by.**  1. loop bound p+4<=end; the record end is not checked against `end` (NOTHING), the writer yasc_errors_emit emits whole records.
2. line 1184.
3. line 1202.

**Tried.**  a2.c, a4.c: same, 6/30 lines: only the early return at 1172-1173 (no yasc error-name section in a C program).

**Open.**  The record walk and the two diagnostics (1174-1202) need a yasc program with error sets; not exercised.

## `tcc_add_linker_symbols`

- hash: 24cf4ed197
- status: draft
- report: ld-boundary-names-override-user-definitions.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Defines hidden default linker symbols: __tcc_rodata_base if referenced, _etext/_edata/_end, init-array bounds and __start_/__stop_ for ALLOC sections whose name is a C identifier.

**Needs.**  1. A script or input definition of a name wins.
2. Only sections with C-identifier names get __start_/__stop_.
3. Stop symbol = data_offset at call time (sections final).

**Checked by.**  1. set_default_linker_sym (ld_script_defines_symbol, find_elf_sym).
2. lines 1245-1256.
3. NOTHING here; the caller calls it after common resolution (tccelf_output.c:1319). Known reports: ld-boundary-names-override-user-definitions.md.

**Tried.**  a2.c (commons, -fcommon), a4.c (__start_/__stop_): same, 31/32 lines. a1, a5, a6, a7, a9 (judged o0: initialized data in a user-named writable section reads 0) are not a tcc bug: GNU ld with the same mps2-an505 script also places the writable orphan `my_sec` after `.data` at 0x80000004, past `__data_end__`, and boot.S copies only `__data_start__..__data_end__` (checked with arm-none-eabi-gcc + ld; see also const-array-named-section-made-writable.md). The `__start_`/`__stop_` span is right. a3.c unclean (hosts disagree on section order), a8.c rejected (`.my_sec` gives no `__start_my_sec` on the hosts).

**Open.**  nothing new; the o0 verdicts above are a property of the test linker script, not of tcc.

## `resolve_common_syms`

- hash: f2e665df52
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves SHN_COMMON symbols into .bss at their alignment and then defines the linker symbols.

**Needs.**  1. st_value (alignment) is a power of two and nonzero.
2. Runs before tcc_add_linker_symbols so _end covers commons.

**Checked by.**  1. NOTHING: section_add(align 0) would give offset 0; the frontend always sets alignment.
2. line 1282 after loop.

**Tried.**  a2.c (commons, -fcommon): same, 7/7 lines; a4.c 5/7.

**Open.**  nothing.

## `build_got_entries`

- hash: e084c3dee5
- status: draft
- report: weak-undefined-called-function-gets-plt-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Walks every allocated relocation section against the symtab in two passes (PLT slots first, or GOT slots first under text/data separation), creates GOT/PLT entries via put_got_entry, and rewrites call relocs to point at the `sym@plt` symbol; finally sets the _GLOBAL_OFFSET_TABLE_ size.

**Needs.**
1. Every reloc type is known (gotplt_entry_type, code_reloc), else an error is reported.
2. Non-allocated sections' relocs (DWARF) create no GOT/PLT entries.
3. An UNDEF/ABS symbol under AUTO_GOTPLT gets an entry; a defined one does not (except via ALWAYS_GOTPLT).
4. Each (symbol, kind) gets exactly one slot; a call reloc rewritten in one pass is not handled again in the other.
5. The JMP_SLOT vs GLOB_DAT pass order matches jmp_slot_pass, and every reloc is seen in exactly one pass.
6. The GOT exists before any put_got_entry; got_sym is the one from the build that created it.
7. A weak undefined symbol with no definition gets no PLT slot (address must stay 0).
8. The dynsym branch (dyn_index / STT type match) picks a PLT slot only for function dynamic symbols.
9. The final GOT symbol size and .rel.plt sh_info are set when the GOT exists.

**Checked by.**
1. 515-519, 586-591
2. 508-510 (sh_info bound-checked, section nullable)
3. 534, 560-572
4. 388 (put_got_entry) + 596/602 pass test; rewritten reloc points to a defined plt sym so the AUTO path hits `continue` at 572
5. 596, 602, 619
6. 607-608; got_sym is only reassigned when !s1->got
7. NOTHING (known report)
8. 555-556 (not run: 550-557 never executed, no dynsym in the judge)
9. 622-625

**Tried.**
- 7: a3.c weak undefined var/function, taken address and guarded call: o0 verdict (exit code 1 vs 0 on host), the known weak-undefined report; not re-investigated.
- 3,4: a1.c, a2.c, a4.c libc functions both called and address-taken, function pointer tables, many globals, hidden vars/functions: same.

**Open.**  Weak: only 4 programs; 42 of 61 lines ran. Never ran: dynsym branch (550-557), jmp_slot label (595-598 in the judge's link mode), build_got inside the loop (608), tcc_error paths (517, 589), the PLT rewrite at 616, final sh_info (623). text_and_data_separation / hot-text / YAFF paths with jmp_slot_pass=1 were not exercised; the second caller (tccelf_output.c:1458, got_sym=0) leaves the GOT symbol size unset, not examined.

## `relocate_syms`

- hash: f9a805a977
- status: draft
- report: weak-undefined-called-function-gets-plt-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Walks a symbol table once: a defined symbol below SHN_LORESERVE gets its section's sh_addr added to st_value; an undefined one is resolved (dlsym, dynsym, `_fp_hw`), set to 0 if weak, otherwise reported as "undefined symbol".

**Needs.**
1. Each symbol table is relocated exactly once (adding sh_addr twice would double the base).
2. Only symbols with a real section index (< SHN_LORESERVE) get a base; ABS/COMMON do not.
3. sym->st_shndx indexes an existing section whose sh_addr is final at the call.
4. An undefined weak symbol gets value 0 and no error; an undefined non-weak one gets an error.
5. st_name of an undefined symbol is valid in the strtab used for lookup (s1->symtab->link).
6. do_resolve == 2 (dynsym) must not touch undefined entries.
7. A weak undefined function still evaluates to 0 once the symbol is used (address taken or called).
8. A name that an input or script defines is not replaced by a boundary default (reports 1, 2 below).

**Checked by.**
1. tccelf_output.c:1572 and :1579, one call per table (grep shows no other caller).
2. line 92.
3. NOTHING (line 95 trusts st_shndx; the producers are not checked here).
4. lines 86-90.
5. lines 46-51; it uses s1->symtab->link even when the table is not s1->symtab, but do_resolve == 2 skips undefined entries (line 43), so it is safe today.
6. line 43.
7. NOTHING (known report weak-undefined-called-function-gets-plt-address.md).
8. NOTHING (known reports ld-boundary-names-override-user-definitions.md, link-without-script-boundary-symbols-end-bss-start.md; that logic is not in this function).

**Tried.**
- 3: section(".foo"), section(".bar") and static or weak definitions, taken by address from a function and from a const table (b3.c): same. Section bases are right.
- 4: weak undefined variable and array, address in an initializer table and through a noinline test (b1.c): same.
- 4/7: weak undefined function whose address is only compared (b2.c): same, gives 0. Taking the address AND calling it (a2.c) returns non-null: the known PLT report.
- 2: a1.c is invalid (alias attribute on a definition: gcc and clang refuse it, judge `rejected`; tcc accepts it), so no alias program ran.

**Open.**  Lines 48-50, 82-83 and 86-90 never ran in these programs: weak undefined symbols seem to be resolved before this function. Not tried: the dlsym path (lines 57-75, tcc -run on a native host, not the ARM target), the dynsym branch, SHN_COMMON.

## `prepare_dynamic_rel`

- hash: a41feed140
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Counts dynamic relocations needed in an allocated section (`TCC_OUTPUT_DYN`) to size its `SHT_RELX` section, and converts `R_X86_64_PC32` against defined `STV_HIDDEN` symbols to `R_X86_64_PLT32`.

**Needs.**
1. Returns a count >= the number of dynamic relocations `x86_64-link.c:relocate` writes into `qrel` for every relocation type (`R_X86_64_32`, `R_X86_64_32S`, `R_X86_64_64`, `R_X86_64_PC32`, `R_X86_64_PC64`).
2. `R_X86_64_PC32` resolves locally in PIE (`output_type != TCC_OUTPUT_DLL`) and for defined `STV_HIDDEN` symbols.
3. Absolute (`SHN_ABS`) or weak undefined `R_X86_64_64` relocations in PIE match `relocate`'s dynamic-reloc emission.

**Checked by.**
1. `prepare_dynamic_rel:299-335` handles `32`/`32S`/`64`/`PC32`, but NOTHING handles `R_X86_64_PC64`, which `source/backend/arch/x86_64/x86_64-link.c:252-263` emits dynamically when `s1->output_type == TCC_OUTPUT_DLL`.
2. `prepare_dynamic_rel:323-335`.
3. `prepare_dynamic_rel:299-313` reserves a slot for every `R_X86_64_64`, matching `x86_64-link.c:182-195` (`x86-64-pie-relative-reloc-rebases-absolute-symbol.md` tracks `SHN_ABS`/weak `R_X86_64_RELATIVE` in `relocate`).

**Tried.**  `out/dyn1.c` (`R_X86_64_64` in `.rodata`/`.data`), `out/dyn2.c`, `out/dyn3.c` (`R_X86_64_PC32` to hidden symbol, lines `325-326`), and `out/dyn4_empty_data.c` (`15 of 17` combined lines ran) all judged `same`.

**Open.**  `TCC_OUTPUT_DLL` (`-shared`) paths (lines `334-335`, and missing `R_X86_64_PC64` case) were not judged because `DIR/judge` builds executables.

## `relocate_section`

- hash: a05a764e00
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.** Applies all relocations in `sr` to section `s` (recording patches on lazy DWARF sections, handling spilled sections, or calling `relocate`), and updates `sr->link` and size for dynamic `SHF_ALLOC` relocation tables.

**Needs.**
1. Non-DWARF target sections (`!is_dwarf`), `sr`, and `symtab_section` are loaded before reading/patching; spilled sections use `section_spill_ptr` and `section_spill_flush`.
2. Lazy DWARF sections (`is_dwarf && s->lazy && !s->materialized`) record `R_DATA_32DW` patches via `add_reloc_patch` (relativizing DWARF-to-DWARF targets by `sh_addr`); materialized DWARF `R_DATA_32DW` relocs write directly with `add32le` without emitting dynamic relocations.
3. For `sr->sh_flags & SHF_ALLOC`, `sr->link` is set to `s1->dynsym` and under `TCC_OUTPUT_DYN` `sr->sh_size` shrinks to the `qrel` entries actually emitted.

**Checked by.**
1. `source/obj/tccelf_reloc.c:146-150, 183-189, 216-217`.
2. `source/obj/tccelf_reloc.c:153-177, 197-212`.
3. `source/obj/tccelf_reloc.c:220-232`.

**Tried.** `out/hello.c` (`same`, 23 of 45 lines) and `out/test_debug.c` (`// flags: -g`, `same`, 34 of 45 lines including lazy DWARF patching).

**Open.** Materialized DWARF path (200-201, 210-211), `section_spill_ptr` error return (186), and `SHF_ALLOC` `sr` shrinking under `TCC_OUTPUT_DYN` (222-229) were not exercised under `judge`.

## `put_got_entry`

- hash: 471210451c
- status: draft
- report: put-got-entry-local-jmp-slot-mismatch.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Allocates a GOT slot (and PLT stub + `sym@plt` symbol when `dyn_reloc_type == R_JMP_SLOT`) for `sym_index`, records its GOT/PLT relocation, and caches the offsets in `sym_attr`.

**Needs.**
1. Duplicate lookups short-circuit when `attr->plt_offset` (for `R_JMP_SLOT`) or `attr->got_offset` (otherwise) is already nonzero.
2. When `s1->dynsym` is present, the `R_RELATIVE` `.got` relocation path is taken only when `!need_plt_entry && sym->st_shndx < SHN_LORESERVE`, and `attr->got_offset` is set to match `got_offset` for `fill_local_got_entries`.
3. When `need_plt_entry`, `.plt` is created if absent, `attr->plt_offset` is created, and `attr->plt_sym` (`sym@plt`) is added to `s1->symtab`.

**Checked by.**
1. `source/obj/tccelf_reloc.c:388-389`.
2. NOTHING (`source/obj/tccelf_reloc.c:422-423` enters `R_RELATIVE` on `.got` for `STB_LOCAL` even when `need_plt_entry == 1` and when `sym->st_shndx >= SHN_LORESERVE`, leaving `attr->got_offset == 0` so `fill_local_got_entries` fails — new report `put-got-entry-local-jmp-slot-mismatch.md`).
3. `source/obj/tccelf_reloc.c:392-400, 453-465`.

**Tried.** `out/test_got_local_data.c` (`same`, local `SHN_ABS` data), `out/test_got_dup.c` (`same`, duplicate GOT entry), `out/test_static.c` (`same`, `!s1->dynsym`), `out/test_abs_local3.c` (`error`: `tcc: error: fill_local_got_entries: huh?`, while `arm-none-eabi-gcc` links cleanly).

**Open.** `put-got-entry-local-jmp-slot-mismatch.md` (and `STB_LOCAL` / `STV_HIDDEN` `SHN_ABS` handling in `R_RELATIVE` / `.dynsym`).

## `tcc_add_runtime`

- hash: 3b85b8fd11
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Resets `s1->filetype` and links pragma libraries, standard C/math/pthread/crtend libraries (unless `-nostdlib`), and ARM FP + `libtcc1` compiler runtime libraries (unless `-nodefaultlibs`) in dependency order.

**Needs.**
1. `s1->filetype` is cleared to `0` so `-Wl,-whole-archive` does not apply to runtime libraries.
2. `-nodefaultlibs` skips all runtime libraries; `-nostdlib` skips standard libraries (`c`, `m`, `pthread`, `crtn.o`) while retaining compiler runtime (ARM FP lib and `libtcc1`).
3. Shared ARM FP lib (`tccelf_arm_fp_lib_is_shared`) is added before `libc`, while static ARM FP archive is added before `libtcc1.a` so `libtcc1.a` resolves FP archive references à la carte.

**Checked by.**
1. `source/obj/tccelf_reloc.c:1057`.
2. `source/obj/tccelf_reloc.c:1060-1061, 1086, 1145`.
3. `source/obj/tccelf_reloc.c:1080-1083, 1138-1143`.

**Tried.** `out/hello.c`, `out/test_bounds.c` (`// flags: -fsanitize=bounds`), `out/test_attrs_ctors.c` (`// float-abi: hard`), `out/test_static.c` — all `same` (12 of 28 lines).

**Open.** `-nodefaultlibs`, shared FP lib (`tccelf_arm_fp_lib_is_shared`), `do_backtrace`, and `option_pthread` paths were not executed under `judge`.
